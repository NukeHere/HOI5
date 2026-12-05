#version 330
uniform vec2 viewOrigin,viewSize;
uniform int mapSize;
uniform float sunAngle;
uniform bool lighting;
in vec2 uv;
out vec4 fragColor;
float hash(vec2 p){uvec2 q=uvec2(ivec2(p));uint n=q.x*1597334677u^q.y*3812015801u;n=(n^(n>>16u))*2246822519u;n=(n^(n>>13u))*3266489917u;return float(n^(n>>16u))*(1./4294967295.);}
float noise(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+vec2(1)),f.x),f.y);}
float fbm(vec2 p){return noise(p)*.57+noise(p*2.03+17.)*.29+noise(p*4.11-9.)*.14;}
float edgeDistance(vec2 p){vec2 low=vec2(-sqrt(3.)*19.,-38.),high=vec2(float(mapSize)*sqrt(3.)*38.,float(mapSize-1)*57.+38.);return length(max(max(low-p,p-high),vec2(0)));}
float heightAt(vec2 p){
 vec2 cell=floor(p/96.);float peaks=0.;
 for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
  vec2 id=cell+vec2(x,y),center=(id+.5)*96.+vec2(hash(id+19.),hash(id-31.))*28.-14.;
  float angle=hash(id+73.)*6.2831853,c=cos(angle),s=sin(angle);vec2 d=p-center;
  vec2 q=vec2(d.x*c+d.y*s,-d.x*s+d.y*c)/vec2(72.,48.);
  float radius=sqrt(dot(q,q)+.0064),theta=atan(q.y,q.x),phase=hash(id+61.)*6.2831853;
  float ribs=1.+(.16*cos(theta*5.+phase)+.10*sin(theta*3.-phase))*smoothstep(.15,.55,radius)*(1.-smoothstep(.80,1.,radius));
  peaks+=pow(max(0.,1.-radius),1.6)*ribs*(205.+hash(id+47.)*100.);
 }
 return 30.+(70.+peaks)*smoothstep(0.,95.,edgeDistance(p));
}
void main(){
 vec2 p=viewOrigin+uv*viewSize;int row=int(round(p.y/57.));float nearest=1e30;ivec2 chosen=ivec2(-1);
 for(int r=row-1;r<=row+1;r++){int q=int(round(p.x/(sqrt(3.)*38.)-.5*float(r&1)));vec2 c=vec2((float(q)+.5*float(r&1))*sqrt(3.)*38.,float(r)*57.);float d=dot(p-c,p-c);if(d<nearest){nearest=d;chosen=ivec2(q,r);}}
 if(all(greaterThanEqual(chosen,ivec2(0)))&&all(lessThan(chosen,ivec2(mapSize))))discard;
 float distance=edgeDistance(p);vec3 fog=vec3(.0706,.0941,.1216);if(distance>420.){fragColor=vec4(fog,1);return;}
 float h=heightAt(p);float grit=fbm(p*.35)-.5;vec3 stone=vec3(125,121,106)/255.+grit*.10;
 stone-=exp(-abs(noise(p*.035)-.49)*65.)*.035;stone+=sin(h*.35+noise(p*.06)*2.5)*.009;
 float snow=smoothstep(195.,250.,h+noise(p*.08)*18.);stone=mix(stone,vec3(.83,.86,.84),snow);
 if(lighting){vec2 g=vec2(heightAt(p+vec2(1.8,0))-heightAt(p-vec2(1.8,0)),heightAt(p+vec2(0,1.8))-heightAt(p-vec2(0,1.8)))/3.6;vec3 n=normalize(vec3(-g,1)),sun=normalize(vec3(-cos(sunAngle),-sin(sunAngle),.85));stone*=.39+max(dot(n,sun),0.)*.91;}
 stone=mix(stone,vec3(.39,.46,.49),smoothstep(100.,260.,h)*.12);stone=mix(stone,fog,smoothstep(280.,420.,distance));fragColor=vec4(stone,1);
}
