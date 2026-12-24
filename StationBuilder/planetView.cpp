#include "planetView.h"
#include "content.h"
#include "exteriorView.h"
#include "terrain.h"
#include "terrainView.h"
#include "tileCatalogue.h"
#include "uiTheme.h"
#include "world.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>

namespace
{
	const double pi = 3.14159265358979;
	const float planetRadius = 1.26e6f;      //world px, at the scale it is played on: only for looks
	const float orbitRadius = 1.11f;         //of the window's height: as big as it is on the screen from orbit
	const float farRadius = 3.f;             //px: as it comes in sight
	const float farTilt = 18.f, siteTilt = 60.f;   //degrees. (60: the way tiles are seen)
	const double groundFrom = 0.83;          //of the way down (scaleShare): the site itself shows
	const double doublings = 9.3;            //about how many times the ground doubles in size on the way down
	const double orbitKm = 120.0;
	const double sightSeconds = 12.0;        //of transit in which the planet is seen, coming or going
	const int pictureWidth = 4096;

	float smooth(float _a, float _b, float _x) { const float t = std::clamp((_x - _a) / (_b - _a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }
	double smoother(double _x) { const double t = std::clamp(_x, 0.0, 1.0); return t * t * t * (t * (6.0 * t - 15.0) + 10.0); }
	float mix(float _a, float _b, double _t) { return float(_a + (_b - _a) * _t); }
	//how far the ground's size has come from what it is in orbit: it eases in and out, and doubles steadily between
	double scaleShare(double _down)
	{
		const double u = std::clamp(_down, 0.0, 1.0), e = 0.16, v = 1.0 / (1.0 - e);
		return u < e ? v * u * u / (2.0 * e) : u < 1.0 - e ? v * (u - e * 0.5) : 1.0 - v * (1.0 - u) * (1.0 - u) / (2.0 * e);
	}
	sf::Vector2f onScreen(vec2 _metres)
	{
		const double x = _metres.x / shipTuning::tileMetres, y = _metres.y / shipTuning::tileMetres;
		return sf::Vector2f(float((x - y) * 32.0), float((x + y) * 16.0));
	}
	double downOf(const vessel& _ship, double _lag)
	{
		const orbitPlan& o = _ship.orbit;
		if (!_ship.aloft())
			return 1.0;
		const double by = _lag / orbitTuning::seconds;
		return std::clamp(o.phase == orbitPhase::up ? o.down + by : o.phase == orbitPhase::down ? o.down - by : 0.0, 0.0, 1.0);
	}

	//the mean colour of a ground's art, 0..1
	sf::Vector3f colourOf(const std::string& _ground)
	{
		static std::map<std::string, sf::Vector3f> known;
		const auto found = known.find(_ground);
		if (found != known.end())
			return found->second;
		sf::Vector3f sum(0.45f, 0.42f, 0.38f);
		sf::Image art;
		if (const std::string file = "tiles/terrain/" + _ground + ".png"; sf::FileInputStream().open(file) && art.loadFromFile(file) && art.getSize().x > 64)
		{
			//(its tile's top is a diamond in the first 1024 x 512: a square out of its middle)
			const sf::Vector2u size = art.getSize();
			double r = 0.0, g = 0.0, b = 0.0, n = 0.0;
			for (unsigned y = 192; y < 320 && y < size.y; y += 4)
				for (unsigned x = 448; x < 576 && x < size.x; x += 4)
				{
					const sf::Color c = art.getPixel(x, y);
					r += c.r; g += c.g; b += c.b; n += 255.0;
				}
			if (n > 0.0)
				sum = sf::Vector3f(float(r / n), float(g / n), float(b / n));
		}
		known[_ground] = sum;
		return sum;
	}

	//---- the shaders ----
	const char* const quadless = "#version 130\n";
	const char* const noises = R"glsl(
uint hash(uvec2 v){ v=v*1664525u+1013904223u; v.x+=v.y*1664525u; v.y+=v.x*1664525u; v^=v>>16u; v.x+=v.y*1664525u; v.y+=v.x*1664525u; v^=v>>16u; return v.x^(v.y*2654435761u); }
float rnd(ivec2 c,int k){ return float(hash(uvec2(c+ivec2(k*7919,k*104729)))&0xffffffu)/16777215.0; }
vec2 rnd2(ivec2 c,int k){ uint h=hash(uvec2(c+ivec2(k*7919,k*104729))); return vec2(float(h&0xffffu),float(h>>16u))/65535.0; }
//value noise -1..1, and its slope
vec3 vn(vec2 p,int k)
{
	vec2 fl=floor(p), f=p-fl; ivec2 i=ivec2(fl);
	vec2 u=f*f*f*(f*(f*6.0-15.0)+10.0), du=30.0*f*f*(f*(f-2.0)+1.0);
	float a=rnd(i,k), b=rnd(i+ivec2(1,0),k), c=rnd(i+ivec2(0,1),k), d=rnd(i+ivec2(1,1),k);
	return vec3(2.0*(a+(b-a)*u.x+(c-a)*u.y+(a-b-c+d)*u.x*u.y)-1.0, 2.0*du*vec2(b-a+(a-b-c+d)*u.y, c-a+(a-b-c+d)*u.x));
}
)glsl";
	const char* const globeHead = R"glsl(
uniform vec2 win;            //px
uniform vec2 S;              //the landing site, px from the window's bottom left, y up
uniform float R, Rf, s;      //the planet's radius on the screen, and at the scale it is played on; s = R / Rf
uniform float tilt;          //the site's upright from the line of sight
uniform vec3 sun;            //in the site's frame: right, up the screen along the ground, up
uniform float noon;          //the sun's height (sine) the colours are for
uniform bool air, wet;       //it has air; it has seas and plants
uniform float seaLevel, siteLand, cover;
uniform int seed;
uniform vec3 shellScale, shellFade, shellAt;
uniform sampler2D site;
uniform bool pictured;
uniform float siteSize;      //the site across, screen px at the scale it is played on
uniform vec3 mean, hazeColour;
uniform float hazeNow, live, fadeIn, time, daylight;
uniform int mode;            //0: the planet; 1: only the land round the site, over it

vec3 oct(vec2 q,int k,int sd)
{
	float a=float(k)*1.3+float(sd); mat2 m=mat2(cos(a),sin(a),-sin(a),cos(a));
	vec3 n=vn(m*q*exp2(float(k))+float(sd%7)*3.7+0.37, k+sd*31);
	return vec3(n.x, n.yz*m);
}
const mat2 turn=mat2(0.8,0.6,-0.6,0.8);
//bowls with rims, one size an octave: height, slope
vec3 craters(vec2 q,int k)
{
	vec2 p=q*exp2(float(k)); ivec2 i=ivec2(floor(p)); vec2 g=vec2(0.0); float h=0.0;
	for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++)
	{
		ivec2 c=i+ivec2(x,y);
		if(rnd(c,k+500+seed*40)>0.42) continue;
		vec2 o=rnd2(c,k+900); float r=0.12+0.3*rnd(c,k+700)*rnd(c,k+701);
		vec2 d=p-(vec2(c)+0.15+0.7*o); float l=length(d), t=l/r;
		if(t>1.7) continue;
		float sl=t<1.0 ? 1.9*t*smoothstep(1.02,0.8,t) : -1.5*exp(-(t-1.0)*4.0)*smoothstep(1.7,1.4,t);
		g+=sl*d/max(l,1e-5); h+=t<1.0 ? t*t-1.0 : 0.3*exp(-(t-1.0)*4.0);
	}
	return vec3(h,g);
}
vec3 siteTex(vec2 X)
{
	vec2 uv=vec2(X.x/siteSize+0.5, 0.5-X.y/(siteSize*0.5));
	return textureLod(site,uv,max(log2(float(textureSize(site,0).x)/(siteSize*s))-0.3,0.0)).rgb;
}
//the landing site, and more like it laid round it with blended edges. X: px at the scale played on, y down
vec3 mosaic(vec2 X,out float home)
{
	vec2 ab=vec2(X.x/siteSize+X.y/siteSize*2.0, X.y/siteSize*2.0-X.x/siteSize); const float sp=0.86;
	vec2 wob=vec2(vn(ab*9.0,3).x+0.5*vn(ab*22.0,4).x, vn(ab*9.0,5).x+0.5*vn(ab*22.0,6).x)*0.02;
	//(alternate rows are pushed along, so that they don't line up. the site's own neighbours stay clear of it)
	ivec2 c0=ivec2(floor(ab/sp)); vec3 sum=vec3(0.0); float ws=1e-5; home=0.0;
	for(int y=0;y<=1;y++) for(int x=0;x<=1;x++)
	{
		ivec2 c=c0+ivec2(x,y); vec2 r=ab-vec2(c)*sp, e=0.48-abs(r+wob); float w=smoothstep(0.0,0.07,min(e.x,e.y));
		if(w<=0.0) continue;
		w*=w; sum+=siteTex(vec2((r.x-r.y)*0.5,(r.x+r.y)*0.25)*siteSize)*w; ws+=w;
		if(c==ivec2(0)) home=w;
	}
	home/=ws; return sum/ws;
}
)glsl";
	const char* const globeGrounds = R"glsl(
vec3 bareGround(vec2 q,out vec2 g)
{
	g=vec2(0.0); float m=0.0;
	for(int k=1;k<9;k++) m+=oct(q,k,seed+5).x*exp2(-0.6*float(k));
	float lim=log2(R/3.0);
	for(int k=1;k<21;k++)
	{
		float f=clamp(lim-float(k),0.0,1.0); if(f<=0.0) break;
		g+=oct(q,k,seed+2).yz*0.20*f;
		vec3 c=craters(turn*q+float(k)*1.7,k); g+=(c.yz*turn)*0.75*f*(k<3?0.6:1.0);
	}
	float dark=mix(smoothstep(-0.42,0.5,m),0.62,exp(-dot(q,q)*60.0));
	g*=mix(1.0,0.7,exp(-dot(q,q)*300.0)*smoothstep(5e3,6e4,R));
	return mean*mix(0.70,1.18,dark);
}
vec3 wetGround(vec2 q,vec3 pos,out vec2 g,out float sea)
{
	float h=0.05-seaLevel, lim=log2(R/2.5); g=vec2(0.0);
	for(int k=1;k<21;k++)
	{
		float f=clamp(lim-float(k),0.0,1.0); if(f<=0.0) break;
		vec3 n=oct(q,k,seed+4); h+=n.x*exp2(-0.85*float(k))*f*1.5; g+=n.yz*exp2(float(k)*0.15-0.15)*0.10*f;
	}
	float near=exp(-dot(q,q)*90.0);
	h=siteLand>0.05 ? mix(h,max(h,siteLand),near) : mix(h,siteLand+(h+seaLevel)*0.25,near);
	float wetness=oct(q,3,21).x*0.6+oct(q,5,22).x*0.3+oct(q,8,23).x*0.25*clamp(lim-8.0,0.0,1.0)+oct(q,11,24).x*0.25*clamp(lim-11.0,0.0,1.0)+oct(q,13,26).x*0.25*clamp(lim-13.0,0.0,1.0);
	float cold=abs(pos.y*0.82+pos.z*0.2+0.1)+0.08*oct(q,4,25).x;
	vec3 dry=vec3(0.52,0.44,0.28), high=vec3(0.40,0.37,0.33), snow=vec3(0.80,0.84,0.86);
	vec3 c=mix(mean*1.06,mean*vec3(0.62,0.74,0.78),smoothstep(-0.1,0.35,wetness));
	c=mix(c,dry,smoothstep(0.1,0.6,-wetness)*0.75*(1.0-near)); c=mix(c,high,smoothstep(0.36,0.66,h)*0.8); c=mix(c,snow,smoothstep(0.74,0.95,h)*0.8);
	c=mix(c,vec3(0.55,0.47,0.33),smoothstep(0.028,0.008,h)*0.8);
	float lake=smoothstep(0.62,0.70,wetness+0.35*oct(q,10,33).x*clamp(lim-10.0,0.0,1.0));
	sea=max(smoothstep(0.010,-0.004,h),lake*0.8);
	c=mix(c,mix(vec3(0.10,0.21,0.26),vec3(0.17,0.33,0.36),smoothstep(-0.18,0.0,h)),sea); g*=1.0-sea*0.95;
	float ice=smoothstep(0.80,0.86,cold+0.05*h); c=mix(c,snow,ice); sea*=1.0-ice;
	return c;
}
//of its octaves those about as wide as the screen and finer count, whatever the scale: so they look like clouds from orbit
//and from just over them
float cloud(vec2 q,float rad,int sd,float cov)
{
	float sum=0.0, ws=0.0;
	q+=vec2(vn(q*3.0,sd).x,vn(q*3.0+9.0,sd+1).x)*0.12*smoothstep(3e4,2e3,rad);
	for(int k=1;k<20;k++)
	{
		float l=rad*exp2(-float(k)); if(l<2.0) break;
		float a=(l<420.0 ? pow(l/420.0,0.8) : pow(420.0/l,0.75))*smoothstep(2.0,5.0,l); sum+=oct(q,k,sd).x*a; ws+=a*a;
	}
	return sum/sqrt(max(ws,1e-6))*1.25+cov;
}
//a place on the globe d radii from the landing site on the screen. q: the way to it over the ground from the site, in radii
void locate(vec2 d,vec3 n,vec3 e2,out vec3 pos,out vec2 q,out float z)
{
	float a=2.0*dot(n.xy,d)+dot(d,d); z=sqrt(max(n.z*n.z-a,0.0));
	vec3 v=vec3(d,-a/(z+n.z)); vec2 t=vec2(v.x,dot(v,e2)); float c=1.0+dot(v,n); pos=vec3(t,c);
	float l=length(t), th=c>0.5?asin(min(l,1.0)):acos(clamp(c,-1.0,1.0)); q=l<1e-4?t:t*th/l;
}
)glsl";
	const char* const globeMain = R"glsl(
void main()
{
	vec2 P=gl_FragCoord.xy;
	vec3 n=vec3(0.0,sin(tilt),cos(tilt)), e2=vec3(0.0,cos(tilt),-sin(tilt));
	vec2 d=(P-S)/R; float over=2.0*dot(n.xy,d)+dot(d,d)-n.z*n.z;   //over 0: past its edge
	vec3 L=sun.x*vec3(1.0,0.0,0.0)+sun.y*e2+sun.z*n;
	float edgepx=(sqrt(max(1.0+over,0.0))-1.0)*R;
	float dark=mix(0.16,0.07,smoothstep(0.002,0.06,s));   //(its night, a little lighter from far off: it is still there to see)
	vec4 col=vec4(0.0);          //(its colour times how much it hides, and that)
	if(air && mode==0)
	{
		float w=min(max(R*0.012,min(R*0.05,5.0)),170.0); vec2 cd=normalize(n.xy+d+1e-6); float lit=clamp(dot(vec3(cd,0.0),L)*1.1+0.55,0.0,1.0);
		col.rgb+=(vec3(0.34,0.55,0.68)*exp(-max(edgepx,0.0)/w)*0.75+vec3(0.15,0.26,0.36)*exp(-max(edgepx,0.0)/(w*3.0))*0.4)*lit;
	}
	if(over<0.0)
	{
		vec3 pos; vec2 q; float z; locate(d,n,e2,pos,q,z); vec3 N=vec3(n.xy+d,z);
		float blend=pictured ? smoothstep(0.06,0.24,s) : 0.0, home=0.0; vec3 ground=vec3(0.0);
		vec2 G=q*Rf, X=vec2(G.x,-G.y*0.5);
		if(blend<1.0)
		{
			vec2 g; float sea=0.0; vec3 base=wet ? wetGround(q,pos,g,sea) : bareGround(q,g);
			vec3 Nb=normalize(N-(g.x*vec3(1.0,0.0,0.0)+g.y*e2)*(wet?0.9:0.62));
			ground=base*(dark+(1.0-dark)*max(dot(Nb,L),0.0)*smoothstep(-0.08,0.12,dot(N,L))/noon);
			ground+=sea*vec3(0.9,0.85,0.7)*pow(max(dot(N,normalize(L+vec3(0.0,0.0,1.0))),0.0),90.0)*0.35;
			vec2 ab=vec2(X.x/siteSize+X.y/siteSize*2.0,X.y/siteSize*2.0-X.x/siteSize), e=0.48-abs(ab); home=smoothstep(0.0,0.07,min(e.x,e.y));
		}
		if(blend>0.0){ float h; vec3 m=mosaic(X,h); ground=mix(ground,m,blend); home=mix(home,h,blend); }
		if(air)
		{
			float day=smoothstep(-0.15,0.35,dot(N,L));
			ground=mix(ground,vec3(0.42,0.58,0.66)*day,clamp(pow(1.0-z,2.5)*0.8*smoothstep(0.6,0.1,s)+0.10*(1.0-smoothstep(0.02,0.6,s)),0.0,0.85));
			ground=mix(ground,hazeColour*daylight,hazeNow);
		}
		float edge=smoothstep(0.0,min(1.5,R*0.3),-edgepx);
		if(mode==1) edge*=1.0-live*home;
		col=mix(col,vec4(ground,1.0),edge);
	}
	if(air && mode==0) for(int i=0;i<3;i++)
	{
		float f=i==0?shellFade.x:i==1?shellFade.y:shellFade.z, sc=i==0?shellScale.x:i==1?shellScale.y:shellScale.z, at=i==0?shellAt.x:i==1?shellAt.y:shellAt.z;
		if(f<=0.0) continue;
		float Rs=Rf*sc*1.004; vec2 dd=(P-mix(win*0.5,S,at))/Rs; float ov=2.0*dot(n.xy,dd)+dot(dd,dd)-n.z*n.z; if(ov>=0.0) continue;
		vec3 pos; vec2 q; float z; locate(dd,n,e2,pos,q,z); vec3 N=vec3(n.xy+dd,z); q.x+=time*2e-5;
		float cov=cover+0.42*oct(q,2,seed+70+i).x+0.55*exp(-dot(q,q)*3e3*(1.0+float(i)))*smoothstep(1e4,6e4,Rs);
		int sd=seed+80+i*3; float a=cloud(q,Rs,sd,cov); if(a<=-0.08) continue;
		float b=cloud(q+sun.xy*9.8/Rs,Rs,sd,cov);
		float thick=smoothstep(-0.05,0.95,a), slope=clamp((b-a)*2.2,-1.0,1.0); a=smoothstep(-0.08,0.62,a)*(0.72+0.28*thick);
		vec3 cc=mix(vec3(0.86,0.86,0.84),vec3(0.44,0.51,0.57),clamp(0.36+slope*0.62-0.18*thick,0.0,1.0))*(dark*0.85+(1.0-dark*0.85)*smoothstep(-0.1,0.45,dot(N,L)));
		col=mix(col,vec4(cc,1.0),a*f*0.92*smoothstep(0.0,0.12,z));
	}
	gl_FragColor=col*fadeIn;
}
)glsl";
	const char* const outlineText = R"glsl(#version 130
uniform sampler2D covered; uniform vec2 win;
void main(){ gl_FragColor=vec4(texture2D(covered,gl_FragCoord.xy/win).a); }
)glsl";
	const char* const heatMain = R"glsl(
uniform sampler2D ship; uniform vec2 win; uniform float hot, time, unit;
float shape(vec2 p,float lod){ return textureLod(ship,p/win,lod).r; }
void main()
{
	vec2 P=gl_FragCoord.xy, p=P/unit; float glow=0.0;
	//the gas comes at it from below and streams up past it
	for(int i=1;i<=22;i++)
	{
		float t=(float(i)-rnd(ivec2(P),3)*min(float(i-1)*0.15,1.0))/22.0, sway=vn(vec2(p.x*0.012,p.y*0.006-time*5.0),11).x*26.0*t;
		glow=max(glow,shape(P+vec2(sway,18.0-t*230.0)*unit,t*3.5)*(1.0-t)*(1.0-t*0.4));
	}
	glow*=hot*(0.72+0.45*vn(vec2(p.x*0.045,p.y*0.004-time*9.0),12).x);
	float on=shape(P,0.0), low=on*(1.0-shape(P-vec2(0.0,16.0)*unit,1.0));
	vec3 round=(vec3(1.0,0.36,0.10)*glow+vec3(1.0,0.72,0.38)*glow*glow*0.7)*0.95;
	gl_FragColor=vec4(mix(round,hot*(vec3(1.0,0.42,0.14)*low*0.8+vec3(0.20,0.06,0.02)),on),1.0);
}
)glsl";
	const char* const dustMain = R"glsl(
uniform vec2 at; uniform float reach, much, time; uniform vec3 colour;
void main()
{
	vec2 e=vec2(gl_FragCoord.x-at.x,(gl_FragCoord.y-at.y)*2.0); float r=length(e)/reach, an=atan(e.y,e.x);
	//(all the way round without a seam)
	vec2 way=vec2(cos(an),sin(an));
	float f=vn(way*2.2+vec2(r*5.0-time*1.6,r*3.0),9).x*0.5+vn(way*5.0+vec2(r*9.0-time*3.0,-r*6.0),10).x*0.3+0.35;
	float ring=smoothstep(0.12,0.5,r)*exp(-pow(max(r-0.55,0.0)*2.3,2.0));
	gl_FragColor=vec4(colour,clamp(f*ring*much*1.5,0.0,0.7));
}
)glsl";

	void fill(sf::RenderTarget& _target, const sf::Shader& _shader, const sf::BlendMode& _blend)
	{
		const sf::View before = _target.getView();
		const sf::Vector2f size(_target.getSize());
		_target.setView(sf::View(sf::FloatRect(0.f, 0.f, size.x, size.y)));
		sf::RenderStates states(&_shader);
		states.blendMode = _blend;
		_target.draw(sf::RectangleShape(size), states);
		_target.setView(before);
	}
	const sf::BlendMode over(sf::BlendMode::One, sf::BlendMode::OneMinusSrcAlpha);
}

namespace planetView
{
	look lookOf(const world& _world, const vessel& _ship, double _lag)
	{
		look l;
		l.seconds = std::max(_world.gameSeconds() - _lag, 0.0);
		if (_ship.aloft())
		{
			l.on = true;
			l.region = _ship.region;
			l.down = downOf(_ship, _lag);
			l.sinking = _ship.orbit.phase == orbitPhase::down;
			return l;
		}
		const travelPlan& t = _ship.travel;
		if (_ship.region >= 0)
		{
			//flying over a landing site
			if (_ship.ship && !_ship.onGrid && !_ship.flight.docked && _world.planetIn(_ship.region))
			{
				l.on = true;
				l.region = _ship.region;
				l.down = 1.0;
			}
			return l;
		}
		if (t.phase != 2 || t.from < 0 || t.to < 0)
			return l;
		//in transit: the one it goes to ahead, near the end; the one it left behind it, at first
		const vec2 way = _world.regionAt(t.to).sector - _world.regionAt(t.from).sector;
		const double length = std::sqrt(way.x * way.x + way.y * way.y), in = std::min(sightSeconds, t.seconds * 0.5);
		if (length < 1e-9 || in <= 0.0)
			return l;
		const double left = t.secondsLeft + _lag, gone = t.seconds - left;
		if (left < in && _world.planetIn(t.to))
		{
			l.region = t.to;
			l.away = std::clamp(left / in, 0.0, 1.0);
			l.course = way / length;
		}
		else if (gone < in && _world.planetIn(t.from))
		{
			l.region = t.from;
			l.away = std::clamp(gone / in, 0.0, 1.0);
			l.course = way / -length;
		}
		l.on = l.region >= 0;
		return l;
	}

	bool groundShows(const vessel& _ship, double _lag)
	{
		return scaleShare(downOf(_ship, _lag)) > groundFrom;
	}

	lighting::sunlight sunOn(const world& _world, const look& _look)
	{
		lighting::sunlight sun = _look.on ? _world.regionAt(_look.region).sun : lighting::sunlight();
		sun.strength *= 1.f - smooth(0.f, 0.7f, float(_look.away));
		return sun;
	}

	float spaceShare(const look& _look) { return 1.f - smooth(0.1f, 0.6f, float(_look.down)); }

	std::string altitude(double _down)
	{
		const double full = std::exp2(doublings) - 1.0, km = orbitKm * (std::exp2(doublings * (1.0 - scaleShare(_down))) - 1.0) / full;
		char text[32];
		if (km >= 1.0)
			std::snprintf(text, sizeof(text), km >= 10.0 ? "%.0f km" : "%.1f km", km);
		else
			std::snprintf(text, sizeof(text), "%.0f m", km * 1000.0 + dockTuning::overGround * shipTuning::deckMetres);
		return text;
	}

	place painter::placeOf(world& _world, vessel& _here, int _shown, const look& _look, const sf::View& _view, sf::Vector2u _window, double _lean) const
	{
		place p;
		const sf::Vector2f window(_window), middle = window * 0.5f;
		p.zoom = window.x / std::max(_view.getSize().x, 1.f);
		const sf::Vector2<double> m = _here.flight.centreOnGrid();
		const sf::Vector2f ship = _here.layout.getIsoLevel(float(_shown))->tileCentreWorld(sf::Vector2f(float(m.x), float(m.y)));
		const sf::Vector2f shipAt = middle + (ship - _view.getCenter()) * p.zoom;
		const float whole = planetRadius * p.zoom, inOrbit = orbitRadius * window.y;
		//(looked at from further off, the planet hardly moves as the view is dragged; the ground under the ship goes with it)
		const sf::Vector2f anchor = middle + (shipAt - middle) * mix(0.3f, 1.f, smoother(_look.down / 0.6));
		const float high = float(_world.heightOf(_here) + _shown) * exteriorView::deckHeight;
		const double down = smoother(_look.down);
		const sf::Vector2f under = anchor + sf::Vector2f(mix(0.22f * window.y, 0.f, down), mix(0.24f * window.y, high * p.zoom, down));
		if (_look.away > 0.0)
		{
			const double close = smoother(1.0 - _look.away);
			p.radius = std::exp2(mix(std::log2(farRadius), std::log2(inOrbit), close));
			p.tilt = mix(farTilt, siteTilt, close) * float(pi) / 180.f;
			const double c = std::cos(_lean), s = std::sin(_lean);
			sf::Vector2f way = onScreen(vec2(_look.course.x * c - _look.course.y * s, _look.course.x * s + _look.course.y * c));
			way /= std::max(std::sqrt(way.x * way.x + way.y * way.y), 1e-3f);
			const sf::Vector2f first = anchor + way * (0.46f * window.y);
			//(its top edge moves steadily, so it stays in sight as it grows)
			const float last = under.y + inOrbit * std::sin(siteTilt * float(pi) / 180.f) - inOrbit;
			const sf::Vector2f centre(mix(first.x, under.x, close), mix(first.y - farRadius, last, close) + p.radius);
			p.site = centre - sf::Vector2f(0.f, p.radius * std::sin(p.tilt));
			p.scale = p.radius / whole;
			p.ground = _view;
			return p;
		}
		p.radius = std::exp2(mix(std::log2(inOrbit), std::log2(whole), scaleShare(_look.down)));
		p.scale = _look.down >= 1.0 ? 1.f : p.radius / whole;
		p.tilt = siteTilt * float(pi) / 180.f;
		p.site = under;
		if (const vessel* land = _world.surfaceOf(_look.region))
		{
			const vec2 centre = _world.gridCorner(_look.region) +
				(vec2(land->gridOffset.x, land->gridOffset.y) + vec2(land->ground->width(), land->ground->depth()) * 0.5) * shipTuning::tileMetres;
			p.site += onScreen(centre - _here.flight.position) * (p.zoom * p.scale);
		}
		//the place straight under the ship goes where it is on the globe
		p.ground = _view;
		if (_look.down < 1.0)
		{
			p.ground.setSize(_view.getSize() / p.scale);
			p.ground.setCenter(ship + sf::Vector2f(0.f, high) - (under - middle) / (p.zoom * p.scale));
		}
		return p;
	}

	float painter::airShare(const look& _look, const place& _place)
	{
		return _look.away > 0.0 ? 0.f : smooth(0.4f, 0.95f, _place.scale);
	}

	bool painter::load()
	{
		if (loaded || failed)
			return loaded;
		failed = true;
		if (!sf::Shader::isAvailable())
			return false;
		const std::string start = std::string(quadless) + noises;
		if (!globe.loadFromMemory(start + globeHead + globeGrounds + globeMain, sf::Shader::Fragment) || !outline.loadFromMemory(outlineText, sf::Shader::Fragment) ||
			!heat.loadFromMemory(start + heatMain, sf::Shader::Fragment) || !dusty.loadFromMemory(start + dustMain, sf::Shader::Fragment))
		{
			std::cout << "[ERROR] planets can't be drawn: their shaders don't work here" << std::endl;
			return false;
		}
		loaded = true;
		failed = false;
		return true;
	}

	void painter::setPlanet(world& _world, int _region, const place& _place, sf::Vector2u _window)
	{
		const region& r = _world.regionAt(_region);
		const regionKindInfo* kind = findRegionKind(r.kind);
		const terrainMaker::siteShape shape = kind ? kind->surface : terrainMaker::siteShape();
		const bool wet = shape.water > 0.0 || shape.sea != 0, air = kind && (kind->hazeAll > 0.0 || kind->hazeLow > 0.0);
		//the sun, all the way round (at night it lights the far side)
		const lighting::sunlight& sun = r.sun;
		const double now = _world.gameSeconds(), h = sun.moves() ? (sun.timeOfDay(now) - 0.5) * 2.0 * pi : 0.0;
		const double azimuth = sun.azimuth * pi / 180.0 + h, elevation = sun.elevation * std::cos(h) * pi / 180.0;
		const float noon = std::max(float(std::sin(sun.elevation * pi / 180.0)), 0.2f);
		globe.setUniform("sun", sf::Glsl::Vec3(float(std::cos(elevation) * std::sin(azimuth)), float(std::cos(elevation) * std::cos(azimuth)), float(std::sin(elevation))));
		globe.setUniform("noon", noon);
		const float bright = 0.85f * std::clamp(sun.strength, 0.2f, 2.f) * noon;   //(as lit ground comes out in the deck view)
		const sf::Vector3f c = colourOf(shape.top);
		globe.setUniform("mean", sf::Glsl::Vec3(c.x * bright, c.y * bright, c.z * bright));
		globe.setUniform("win", sf::Glsl::Vec2(_window));
		globe.setUniform("S", sf::Glsl::Vec2(_place.site.x, float(_window.y) - _place.site.y));
		globe.setUniform("R", _place.radius);
		globe.setUniform("Rf", _place.radius / _place.scale);
		globe.setUniform("s", _place.scale);
		globe.setUniform("tilt", _place.tilt);
		globe.setUniform("air", air);
		globe.setUniform("wet", wet);
		globe.setUniform("seaLevel", shape.sea == 2 ? 0.45f : shape.sea == 1 ? 0.2f : float(shape.water) * 0.3f);
		globe.setUniform("siteLand", shape.sea == 2 ? -0.03f : shape.sea == 1 ? 0.02f : 0.1f);
		globe.setUniform("cover", -0.33f + (kind ? float(kind->rainShare) * 0.25f : 0.f));
		globe.setUniform("seed", int(r.seed % 97u));
		globe.setUniform("site", shown.texture);
		globe.setUniform("pictured", shown.region == _region);
		const vessel* land = _world.surfaceOf(_region);
		globe.setUniform("siteSize", float(land ? land->ground->width() : shape.size) * 64.f * _place.zoom);
		const lighting::haze haze = _world.airOf(_region);
		const float light = sun.at(now).strength * noon * 0.85f + 0.15f;
		globe.setUniform("hazeColour", sf::Glsl::Vec3(haze.colour.x, haze.colour.y, haze.colour.z));
		globe.setUniform("daylight", std::min(light, 1.f));
	}

	void painter::takePicture(sf::RenderWindow& _window, world& _world, vessel& _here, int _shown, const look& _look, const lighting::settings& _options)
	{
		if (!_look.on || _look.away > 0.0 || !load())
			return;
		vessel* land = const_cast<vessel*>(_world.surfaceOf(_look.region));
		if (!land || !land->ground)
			return;
		lighting::sunlight& sun = _world.regionAt(_look.region).sun;
		const lighting::sunlight now = sun.at(_world.gameSeconds());
		auto stale = [&](const picture& _p) {
			return _p.region != _look.region || std::abs(_p.elevation - now.elevation) > 4.f || std::abs(std::remainder(_p.azimuth - now.azimuth, 360.f)) > 8.f ||
				std::abs(_p.strength - now.strength) > 0.12f;
		};
		if (part < 0)
		{
			//(in orbit it isn't seen yet; over the site only once its edge is in sight, or before going up)
			if (_look.down <= 0.0 || !stale(shown))
				return;
			if (_look.down >= 1.0 && _here.orbit.phase != orbitPhase::lift &&
				!edgeInSight(placeOf(_world, _here, _shown, _look, _window.getView(), _window.getSize(), 0.0), _window.getSize(), land->ground->width()))
				return;
			const unsigned wide = std::max({ unsigned(pictureWidth), _window.getSize().x, _window.getSize().y * 2 });
			if (making.texture.getSize().x != wide && !making.texture.create(wide, wide / 2))
				return;
			making.region = _look.region;
			making.azimuth = now.azimuth;
			making.elevation = now.elevation;
			making.strength = now.strength;
			part = 0;
		}
		if (making.region != _look.region)
		{
			part = -1;
			return;
		}
		//one part of it, drawn as the site is, in the window (which is cleared after)
		const sf::Vector2u size = making.texture.getSize(), window = _window.getSize();
		if (window.x > size.x || window.y > size.y)
		{
			part = -1;   //(the window grew)
			return;
		}
		const int across = int((size.x + window.x - 1) / window.x), rows = int((size.y + window.y - 1) / window.y);
		const unsigned x = std::min(unsigned(part % across) * window.x, size.x - window.x), y = std::min(unsigned(part / across) * window.y, size.y - window.y);
		const float zoom = float(land->ground->width()) * 64.f / float(size.x);
		const int flat = -land->deckOffset, decks = land->layout.getLayerListSize();
		const int deck = std::clamp((_here.parking ? _here.parkDeck : 0) + _shown + flat, 0, decks - 1);   //(as surroundings has it: its mesh is kept)
		isometricLevel& level = *land->layout.getIsoLevel(float(deck));
		const float half = float(land->ground->width() + 1) * 0.5f;
		const sf::Vector2f middle = level.tileCentreWorld(sf::Vector2f(half, half)) + sf::Vector2f(0.f, float(deck - flat) * exteriorView::deckHeight);
		const sf::View before = _window.getView();
		_window.setView(sf::View(middle + sf::Vector2f(float(x) + float(window.x) * 0.5f - float(size.x) * 0.5f, float(y) + float(window.y) * 0.5f - float(size.y) * 0.5f) * zoom,
			sf::Vector2f(window) * zoom));
		_window.clear(sf::Color::Black);
		land->groundMesh.setFade({}, 0.f);
		land->groundMesh.update(*land->ground, level, deck, true);
		lighting::deck own;
		own.level = &level;
		own.levelIndex = deck;
		own.of = &land->layout;
		own.power = &land->power;
		own.machines = &land->machines;
		own.ground = &land->groundMesh;
		own.builtOnly = true;
		light.options = _options;
		light.options.enabled = true;
		light.options.particles = false;
		light.sun = &sun;
		light.gameSeconds = _world.gameSeconds();
		const bool drawn = light.draw(_window, { own }, 0.f, true, false);
		if (drawn)
			//(the window's rows come from the bottom up)
			making.texture.update(_window, x, size.y - window.y - y);
		_window.setView(before);
		if (!drawn)
		{
			part = -1;
			return;
		}
		if (++part < across * rows)
			return;
		part = -1;
		making.texture.setSmooth(true);
		making.texture.generateMipmap();
		shown.texture.swap(making.texture);
		std::swap(shown.region, making.region);
		std::swap(shown.azimuth, making.azimuth);
		std::swap(shown.elevation, making.elevation);
		std::swap(shown.strength, making.strength);
	}

	bool painter::edgeInSight(const place& _place, sf::Vector2u _window, int _tiles)
	{
		const float across = float(_tiles) * 64.f * _place.zoom * _place.scale;
		for (const sf::Vector2f c : { sf::Vector2f(0.f, 0.f), sf::Vector2f(float(_window.x), 0.f), sf::Vector2f(0.f, float(_window.y)), sf::Vector2f(_window) })
		{
			const sf::Vector2f d = (c - _place.site) / across;
			if (std::max(std::abs(d.x + 2.f * d.y), std::abs(2.f * d.y - d.x)) > 0.38f)
				return true;
		}
		return false;
	}

	void painter::drawGlobe(sf::RenderWindow& _window, world& _world, const look& _look, const place& _place)
	{
		//(once the site itself covers for it, the land round that is all there is of the planet)
		if (!_look.on || _look.down >= 1.0 || liveShare(_place) >= 1.f || !load())
			return;
		setPlanet(_world, _look.region, _place, _window.getSize());
		//three layers of cloud, each as big as its own height makes it, until the ship is through it
		const float high = 1.f / _place.scale - 1.f;
		float scale[3], fade[3], at[3];
		const float levels[3] = { 34.f, 12.f, 4.2f };
		for (int i = 0; i < 3; i++)
		{
			const float over = high - levels[i];
			scale[i] = over > 0.f ? 1.f / (1.f + over) : 0.f;
			fade[i] = over > 0.f ? 1.f - smooth(1.5f, 4.5f, (1.f + high) / (1.f + over)) : 0.f;
			at[i] = std::max(0.f, over / std::max(high, 0.01f));
		}
		globe.setUniform("shellScale", sf::Glsl::Vec3(scale[0], scale[1], scale[2]));
		globe.setUniform("shellFade", sf::Glsl::Vec3(fade[0], fade[1], fade[2]));
		globe.setUniform("shellAt", sf::Glsl::Vec3(at[0], at[1], at[2]));
		globe.setUniform("live", 0.f);
		globe.setUniform("hazeNow", 0.f);
		globe.setUniform("fadeIn", _look.away > 0.0 ? smooth(1.f, 0.85f, float(_look.away)) : 1.f);
		globe.setUniform("time", float(std::fmod(_look.seconds, 20000.0)));
		globe.setUniform("mode", 0);
		fill(_window, globe, over);
	}

	float painter::liveShare(const place& _place) { return smooth(0.36f, 0.54f, _place.scale); }

	void painter::drawLand(sf::RenderWindow& _window, world& _world, vessel& _here, const look& _look, const place& _place)
	{
		const vessel* land = _look.on && _look.away <= 0.0 ? _world.surfaceOf(_look.region) : nullptr;
		if (!land || !land->ground || !load())
			return;
		const float live = liveShare(_place);
		if (_look.down >= 1.0 ? edgeInSight(_place, _window.getSize(), land->ground->width()) : live > 0.f || groundShows(_here, 0.0))
		{
			setPlanet(_world, _look.region, _place, _window.getSize());
			const lighting::haze haze = _world.airOf(_look.region);
			globe.setUniform("live", live);
			globe.setUniform("hazeNow", std::clamp((haze.all + haze.low * 0.25f) * airShare(_look, _place), 0.f, 0.9f));
			globe.setUniform("fadeIn", 1.f);
			globe.setUniform("mode", 1);
			fill(_window, globe, over);
		}
		//dust, thrown up as it comes down the last deck or two
		if (_look.down >= 1.0 && _here.parking && _here.flight.order == flightOrder::dock)
		{
			const float over = float(_here.height - _here.parkDeck), much = smooth(1.8f, 0.5f, over) * smooth(0.f, 0.12f, over);
			if (much > 0.f)
			{
				const regionKindInfo* kind = findRegionKind(_world.regionAt(_look.region).kind);
				const bool air = kind && (kind->hazeAll > 0.0 || kind->hazeLow > 0.0);
				const lighting::sunlight sun = _world.regionAt(_look.region).sun.at(_world.gameSeconds());
				const float light = 0.15f + 1.2f * sun.strength * std::sin(sun.elevation * float(pi) / 180.f);
				const sf::Vector3f c = colourOf(kind ? kind->surface.top : "regolith");
				const sf::Vector2<double> m = _here.flight.centreOnGrid();
				const int shown = _here.layout.getCurrentLevel();
				const sf::Vector2f ship = _here.layout.getIsoLevel(float(shown))->tileCentreWorld(sf::Vector2f(float(m.x), float(m.y))) +
					sf::Vector2f(0.f, float(over + shown) * exteriorView::deckHeight);
				const sf::Vector2i at = _window.mapCoordsToPixel(ship);
				dusty.setUniform("at", sf::Glsl::Vec2(float(at.x), float(_window.getSize().y) - float(at.y)));
				dusty.setUniform("reach", float(_here.flight.radius() / shipTuning::tileMetres * 45.0 * 1.6) * _place.zoom);
				dusty.setUniform("much", much * (air ? 0.15f : 0.75f));
				dusty.setUniform("time", float(std::fmod(_look.seconds, 1000.0)));
				dusty.setUniform("colour", sf::Glsl::Vec3(std::min(c.x * light, 1.f), std::min(c.y * light, 1.f), std::min(c.z * light, 1.f)));
				fill(_window, dusty, sf::BlendAlpha);
			}
		}
	}

	void painter::drawHeat(sf::RenderWindow& _window, world& _world, const look& _look, const sf::Texture& _covered)
	{
		if (!_look.on || !_look.sinking || !load())
			return;
		const regionKindInfo* kind = findRegionKind(_world.regionAt(_look.region).kind);
		if (!kind || (kind->hazeAll <= 0.0 && kind->hazeLow <= 0.0))
			return;
		const float down = float(_look.down), glow = smooth(0.16f, 0.29f, down) * (1.f - smooth(0.39f, 0.53f, down));
		if (glow <= 0.f)
			return;
		const sf::Vector2u half(std::max(_window.getSize().x / 2, 1u), std::max(_window.getSize().y / 2, 1u));
		if (shipShape.getSize() != half)
		{
			if (!shipShape.create(half.x, half.y))
				return;
			shipShape.setSmooth(true);
		}
		outline.setUniform("covered", _covered);
		outline.setUniform("win", sf::Glsl::Vec2(half));
		fill(shipShape, outline, sf::BlendNone);
		shipShape.display();
		shipShape.generateMipmap();
		const sf::Vector2f size(_window.getSize());
		heat.setUniform("ship", shipShape.getTexture());
		heat.setUniform("win", size);
		heat.setUniform("hot", glow);
		heat.setUniform("time", float(std::fmod(_look.seconds, 1000.0)));
		heat.setUniform("unit", size.x / std::max(_window.getView().getSize().x, 1.f) * 2.f);
		fill(_window, heat, sf::BlendAdd);
	}

	void painter::drawMarker(const world& _world, const look& _look, const place& _place, float _scale) const
	{
		if (!_look.on || _look.away > 0.0)
			return;
		const float share = 1.f - smooth(0.1f, 0.2f, float(_look.down));
		if (share <= 0.f)
			return;
		ImDrawList* dl = ImGui::GetBackgroundDrawList();
		ImVec4 tint = uiTheme::bright();
		tint.w *= share;
		const ImU32 c = uiTheme::u32(tint);
		const ImVec2 at(_place.site.x, _place.site.y);
		const float w = 22.f * _scale, h = 11.f * _scale;
		dl->AddQuad(ImVec2(at.x - w, at.y), ImVec2(at.x, at.y - h), ImVec2(at.x + w, at.y), ImVec2(at.x, at.y + h), c, 2.f);
		const std::string text = _world.regionAt(_look.region).name + "  landing site";
		const ImVec2 to(at.x + w + 8.f * _scale, at.y - ImGui::GetFontSize() * 0.5f);
		dl->AddText(ImVec2(to.x + 1.f, to.y + 1.f), IM_COL32(0, 0, 0, int(200.f * share)), text.c_str());
		dl->AddText(to, c, text.c_str());
	}
}
