#version 330
uniform sampler2D colorMap,heightMap,gridMap,planeMap,waterInfo,shadowMap,hudMap,trailMap,flowMap;
uniform vec2 worldSize,pan,impact;
uniform float seconds,sunAngle,zoom,effectAge;
uniform float nearDetail;
uniform bool lighting,showGrid,wind,weather;
uniform int effect;
#ifdef HOI5_NATIVE_SURFACE
const bool surfaceMode=true;
#else
uniform bool surfaceMode;
#endif
uniform bool useAirLayers;
uniform sampler2D airTrailScreen,airPlaneScreen;
uniform vec2 airOrigin,airSize;
uniform int eventCount;
uniform vec2 eventPosition[16];
uniform float eventAges[16];
uniform float eventKinds[16];
uniform int mapSize;
uniform vec2 worldOffset;
in vec2 uv;
out vec4 fragColor;

float h(vec2 p) { return texture(heightMap,p).r; }
float hash(vec2 p) {
    uvec2 q=uvec2(ivec2(p));
    uint n=q.x*1597334677u^q.y*3812015801u;
    n=(n^(n>>16u))*2246822519u; n=(n^(n>>13u))*3266489917u;
    return float(n^(n>>16u))*(1./4294967295.);
}
float noise(vec2 p) {
    vec2 i=floor(p),f=fract(p); f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+vec2(1)),f.x),f.y);
}
float fbm(vec2 p) { return noise(p)*.57+noise(p*2.03+17.)*.29+noise(p*4.11-9.)*.14; }
vec4 cubicWeights(float t){
    return vec4(t*(-.5+t*(1.-.5*t)),1.+t*t*(-2.5+1.5*t),t*(.5+t*(2.-1.5*t)),t*t*(-.5+.5*t));
}
vec4 closeColor(vec2 p){
    vec2 size=vec2(textureSize(colorMap,0)),pixel=p*size-.5,base=floor(pixel),f=pixel-base;
    vec4 x=cubicWeights(f.x),y=cubicWeights(f.y);vec2 middle=vec2(x.y+x.z,y.y+y.z);
    vec2 a=(base-.5)/size,b=(base+vec2(x.z,y.z)/middle+.5)/size,c=(base+2.5)/size;
    return clamp(texture(colorMap,vec2(a.x,a.y))*x.x*y.x+texture(colorMap,vec2(b.x,a.y))*middle.x*y.x+texture(colorMap,vec2(c.x,a.y))*x.w*y.x+
                 texture(colorMap,vec2(a.x,b.y))*x.x*middle.y+texture(colorMap,b)*middle.x*middle.y+texture(colorMap,vec2(c.x,b.y))*x.w*middle.y+
                 texture(colorMap,vec2(a.x,c.y))*x.x*y.w+texture(colorMap,vec2(b.x,c.y))*middle.x*y.w+texture(colorMap,c)*x.w*y.w,0.,1.);
}
vec2 closeHeightGradient(vec2 p){
    vec2 size=vec2(textureSize(heightMap,0)),pixel=p*size-.5,base=floor(pixel),f=pixel-base;
    vec4 x=cubicWeights(f.x),y=cubicWeights(f.y);
    vec4 dx=vec4(-.5+2.*f.x-1.5*f.x*f.x,-5.*f.x+4.5*f.x*f.x,.5+4.*f.x-4.5*f.x*f.x,-f.x+1.5*f.x*f.x);
    vec4 dy=vec4(-.5+2.*f.y-1.5*f.y*f.y,-5.*f.y+4.5*f.y*f.y,.5+4.*f.y-4.5*f.y*f.y,-f.y+1.5*f.y*f.y);
    vec2 gradient=vec2(0);
    for(int j=0;j<4;j++)for(int i=0;i<4;i++){float value=h((base+vec2(i-1,j-1)+.5)/size);gradient+=value*vec2(dx[i]*y[j],x[i]*dy[j]);}
    return gradient;
}
float lineDistance(vec2 p,vec2 a,vec2 b) {
    vec2 v=b-a; float t=clamp(dot(p-a,v)/max(dot(v,v),.001),0.,1.);
    return length(p-a-v*t);
}
vec2 flight(float t,int i) {
    float phase=t*.115+float(i)*1.6;
    return vec2(.48+sin(phase)*.285,.36+float(i)*.19+cos(phase)*.095);
}
vec4 aircraft(vec2 p,vec2 center,vec2 forward,float scale) {
    vec2 delta=(p-center)*worldSize;
    vec2 side=vec2(-forward.y,forward.x);
    vec2 t=vec2(dot(delta,side),-dot(delta,forward))/scale+.5;
    if(any(lessThan(t,vec2(0)))||any(greaterThan(t,vec2(1)))) return vec4(0);
    return texture(planeMap,t);
}

float eventWave(vec2 original,vec2 impact,float a,int effect){bool nuclear=effect==2;
    vec2 blast=(original-impact)*worldSize;
    float distance=length(blast);
    float waveRadius=(nuclear?88.:effect==3?49.:24.)*a;
    float waveWidth=7.+a*2.8;
    float wavePosition=(distance-waveRadius)/waveWidth;
    return exp(-wavePosition*wavePosition)*exp(-a*.4);
}
vec2 eventWarp(vec2 original,vec2 impact,float effectAge,int effect){vec2 p=original;
    float a=max(effectAge,0.);
    bool nuclear=effect==2;
    bool effectActive=effect>0&&effectAge>=0.;
    vec2 blast=(original-impact)*worldSize;
    float distance=length(blast);
    float waveRadius=(nuclear?88.:effect==3?49.:24.)*a;
    float waveWidth=7.+a*2.8;
    float wavePosition=(distance-waveRadius)/waveWidth;
    float wave=exp(-wavePosition*wavePosition)*exp(-a*.4);
    // Compression then expansion of the entire scene, including water and its reflections.
    if(effectActive&&nuclear&&a<7.) {
        vec2 radial=blast/max(distance,1.);
        p+=radial*sin(wavePosition*2.1)*wave*7.2/worldSize;
    }
return p;
}
vec3 eventDecal(vec3 col,vec2 p,vec2 impact,float effectAge,int effect,float baseAlpha){float a=max(effectAge,0.);bool nuclear=effect==2;bool effectActive=effect>0&&effectAge>=0.;
    // A ground decal outlives the smoke and fades continuously; no 12-second cutoff.
    if(effectActive&&a<60.) {
        vec2 q=(p-impact)*worldSize; if(surfaceMode) q.y=-q.y;
        float r=nuclear?48.:effect==3?23.:8.;
        float d=length(q);
        if(d<r*3.) {
            float rough=fbm(q*.12)*.2+.9;
            float scorch=(1.-smoothstep(r*.4,r*2.5,d*rough))*smoothstep(.1,1.2,a)*(1.-smoothstep(6.,42.,a));
            col=mix(col,col*vec3(.34,.30,.24),scorch*.7);
            float bowl=1.-smoothstep(r*.2,r,d*rough);
            float rim=exp(-pow((d*rough-r*.9)/(r*.14),2.));
            float craterFade=(1.-smoothstep(15.,60.,a))*smoothstep(.2,1.2,a)*(1.-baseAlpha);
            col=mix(col,col*(.62+q.y/max(r,1.)*.12),bowl*.7*craterFade);
            col+=vec3(.12,.10,.065)*rim*craterFade;
        }
    }

return col;
}
vec3 eventCloud(vec3 col,vec2 p,vec2 original,vec2 impact,float effectAge,int effect,vec3 sun){float a=max(effectAge,0.);bool nuclear=effect==2;bool effectActive=effect>0&&effectAge>=0.;
float wave=eventWave(original,impact,a,effect);
    if(effectActive&&a<17.) {
        float radius=nuclear?72.:effect==3?29.:13.;
        vec2 q=(p-impact)*worldSize; if(surfaceMode) q.y=-q.y;
        float flash=exp(-dot(q,q)/(radius*radius*(nuclear?2.7:1.3)))*exp(-a*(nuclear?1.9:12.));
        col+=flash*(nuclear?vec3(1.65,1.13,.48):vec3(.65,.27,.055));
        col+=wave*vec3(.42,.34,.19)*(nuclear?.45:effect==3?.27:.11);
        if(!nuclear&&a<2.2&&length(q)<radius*(2.5+a*2.)) {
            // A quick orange core, a ground-level dust kick and ballistic fragments.
            float dustNoise=fbm(q*.075-vec2(a*.3,0));
            vec2 dustSize=vec2(radius*(.6+a*1.5),radius*(.45+a*.65));
            float dust=1.-smoothstep(.35,1.1,length(q/dustSize)+(dustNoise-.5)*.25);
            dust*=smoothstep(.015,.14,a)*exp(-a*1.9)*.35;
            col=mix(col,vec3(.46,.40,.28),dust);
            float fireCore=1.-smoothstep(.35,1.05,length(q)/(radius*(.35+a))+(dustNoise-.5)*.35);
            col=mix(col,vec3(1.3,.46,.075),fireCore*exp(-a*7.)*.6);
            for(int j=0;j<8;j++) {
                float fi=float(j);
                float angle=fi*2.3999;
                vec2 velocity=vec2(cos(angle),sin(angle))*(18.+hash(vec2(fi,5.))*24.);
                vec2 point=velocity*a+vec2(0,14.*a*a);
                vec2 tangent=normalize(velocity+vec2(0,28.*a));
                float fragment=1.-smoothstep(.12,.55,lineDistance(q,point,point-tangent*(.7+a*.8)));
                fragment*=exp(-a*2.7)*smoothstep(0.,.04,a);
                col=mix(col,mix(vec3(.12,.10,.07),vec3(1.,.50,.12),exp(-a*5.)),fragment*.85);
            }
        }
        vec2 drift=wind?vec2(4.,-1.6)*a:vec2(0);
        float rise=min(a,6.)*(nuclear?21.:4.8);
        float mushroom=nuclear?(1.-smoothstep(3.,6.,a))*smoothstep(.15,.55,a):0.;
        if(mushroom>.001) {
            // A distinct early cap and stem, followed by the approved diffuse cloud.
            float earlyRise=min(a,4.)*31.;
            vec2 stem=q-drift*.45+vec2(0,earlyRise*.46);
            vec2 stemSize=vec2(radius*(.105+min(a,4.)*.018),max(6.,earlyRise*.56));
            vec2 v=stem/stemSize;
            if(abs(v.x)<1.7&&abs(v.y)<1.35) {
                float n=fbm(stem*.065+vec2(a*.1,0));
                float density=(1.-smoothstep(.35,1.08,abs(v.x)+(n-.5)*.24))*(1.-smoothstep(.65,1.2,abs(v.y)));
                float columnLight=clamp(.65-v.x*.25+(n-.5)*.4,.15,.95);
                vec3 tone=mix(vec3(.25,.25,.21),vec3(.75,.69,.56),columnLight);
                tone=mix(tone,vec3(1.3,.65,.20),exp(-a*.8)*smoothstep(-.2,.9,v.y)*.65);
                col=mix(col,tone,density*.68*mushroom);
            }
            vec2 capSize=vec2(radius*(.33+min(a,4.)*.24),radius*(.20+min(a,4.)*.13));
            vec2 c=(q-drift+vec2(0,earlyRise))/capSize;
            if(length(c)<1.6) {
                vec2 np=(q-drift)*.045+vec2(-a*.08,a*.12);
                float n=fbm(np);
                vec2 silhouette=vec2(c.x,c.y*(c.y>0.?1.25:1.));
                float density=1.-smoothstep(.65,1.10,length(silhouette)+(n-.5)*.24);
                vec2 bump=vec2(fbm(np+vec2(.17,0))-fbm(np-vec2(.17,0)),
                               fbm(np+vec2(0,.17))-fbm(np-vec2(0,.17)));
                vec3 norm=normalize(vec3(c.x+bump.x*3.,c.y*.8+bump.y*3.,.75));
                float light=clamp(.42+dot(norm,sun)*.48+(n-.5)*.18,.08,1.);
                vec3 tone=mix(vec3(.22,.23,.20),vec3(.81,.75,.61),light);
                tone=mix(tone,vec3(1.5,.67,.16),exp(-a*.9)*smoothstep(-.3,.8,c.y)*.65);
                col=mix(col,tone,(1.-exp(-density*3.5))*.90*mushroom);
            }
        }
        vec2 cap=q-drift+vec2(0,rise);
        vec2 size=vec2(radius*(.30+min(a,8.)*.46),radius*(.26+min(a,8.)*.30));
        vec2 c=cap/max(size,vec2(1));
        if(length(c)<2.1) {
            // One advected density field replaces the ring of separate round puffs.
            vec2 npos=cap*.035+vec2(-a*.2,a*.12);
            vec2 warp=vec2(fbm(npos+7.),fbm(npos-19.))-.5;
            float n=fbm(npos+warp*2.);
            float irregular=length(c+warp*(.35+a*.03))+(.5-n)*.48;
            float density=1.-smoothstep(.48,1.12,irregular);
            density*=smoothstep(.03,.38,a)*(1.-smoothstep(2.,14.,a));
            density*=mix(.45,1.,n)*exp(-a*.055);
            vec3 cloudNormal=normalize(vec3(c*1.1,.7));
            float light=clamp(.42+dot(cloudNormal,sun)*.5+(n-.5)*.24,.08,1.);
            vec3 smoke=mix(vec3(.15,.16,.15),vec3(.76,.71,.60),light);
            float fire=exp(-a*(nuclear?.65:2.))*smoothstep(-.8,.7,c.y);
            smoke=mix(smoke,vec3(1.7,.67,.12),fire*.7);
            float opacity=(1.-exp(-density*1.7))*(nuclear?.76*(1.-mushroom):.60);
            col=mix(col,smoke,opacity);
        }
        if(nuclear&&a>.15) {
            // Narrow translucent stem below the cap; turbulence breaks its outline.
            vec2 stem=q-drift*.6+vec2(0,rise*.46);
            vec2 sizeStem=vec2(radius*(.13+a*.018),max(6.,rise*.52));
            vec2 v=stem/sizeStem;
            if(abs(v.x)<1.8&&abs(v.y)<1.4) {
                float turbulence=fbm(stem*.06+vec2(a*.1,0));
                float density=(1.-smoothstep(.4,1.1,abs(v.x)+turbulence*.35))*(1.-smoothstep(.6,1.2,abs(v.y)));
                density*=smoothstep(.1,.6,a)*(1.-smoothstep(3.,12.,a));
                vec3 stemColor=mix(vec3(.48,.43,.33),vec3(1.6,.68,.12),exp(-a*.8));
                col=mix(col,stemColor,density*.38*(1.-mushroom));
            }
        }
    }
return col;
}

void main() {
    vec2 screen=vec2(uv.x,1.-uv.y);
    vec2 original=surfaceMode?uv:pan+(screen-.5)*zoom;
    if(surfaceMode&&mapSize>0){
        vec2 point=worldOffset+original*worldSize;
        int row=int(round(point.y/57.));float nearest=1e30;ivec2 chosen=ivec2(-1);
        for(int r=row-1;r<=row+1;r++){
            int column=int(round(point.x/(sqrt(3.)*38.)-.5*float(r&1)));
            for(int q=column-1;q<=column+1;q++){
                vec2 center=vec2((float(q)+.5*float(r&1))*sqrt(3.)*38.,float(r)*57.);
                float d=dot(point-center,point-center);if(d<nearest){nearest=d;chosen=ivec2(q,r);}
            }
        }

    }
    vec2 p=original;
    if(surfaceMode){for(int i=0;i<eventCount;i++)p+=eventWarp(original,eventPosition[i],eventAges[i],int(eventKinds[i]))-original;}
    else p=eventWarp(original,impact,effectAge,effect);
    vec2 texel=surfaceMode?1./vec2(textureSize(heightMap,0)):1./worldSize;
    vec4 base=texture(colorMap,p);
    vec4 info=texture(waterInfo,p);
    float pixelsPerTexel=1./max(max(length(dFdx(p*vec2(textureSize(colorMap,0)))),length(dFdy(p*vec2(textureSize(colorMap,0))))),.001);
    float closeDetail=surfaceMode?max(nearDetail,smoothstep(3.,5.4,pixelsPerTexel)):0.;
    if(closeDetail>.001)base=mix(base,closeColor(p),closeDetail);
    vec3 col=base.rgb;
    vec3 sun=normalize(vec3(-cos(sunAngle),-sin(sunAngle),.85));
    float z=h(p);
    float dx=(h(p+vec2(texel.x,0))-h(p-vec2(texel.x,0)))*.5;
    float dy=(h(p+vec2(0,texel.y))-h(p-vec2(0,texel.y)))*.5;
    if(closeDetail>.001&&base.a<.02){
        vec2 point=worldOffset+p*worldSize;
        float grass=smoothstep(.015,.07,base.g-base.r)*smoothstep(.05,.13,base.g-base.b)*smoothstep(.34,.48,base.g);
        float foliage=smoothstep(.04,.10,base.g-base.r)*(1.-smoothstep(.30,.46,base.g));
        float stone=smoothstep(.035,.10,base.r-base.b)*(1.-grass)*(1.-foliage);
        float footprint=max(length(dFdx(point)),length(dFdy(point)));
        float grain=(noise(point*.95)-.5)*.65+(noise(point*1.9+31.)-.5)*.35*(1.-smoothstep(.28,.65,footprint*1.9));
        float fibers=sin(point.x*3.1+noise(point*.7)*4.)*sin(point.y*.83+noise(point*.31)*3.);
        fibers*=1.-smoothstep(.3,.7,footprint*3.1);
        float crack=exp(-abs(noise(point*.72+83.)-.5)*48.);
        col+=closeDetail*(1.-info.b)*(vec3(.080,.095,.040)*(grain*grass+fibers*grass*.28)+vec3(.045,.060,.030)*grain*foliage+vec3(.065,.060,.045)*(grain*.65-crack*.45)*stone);
        // The near material pass is anchored in world coordinates and filtered
        // by the pixel footprint: it never regenerates chunks or shimmers on zoom.
        float resolved=1.-smoothstep(.38,.85,footprint);
        float leaves=(noise(point*1.35+19.)-.5)*resolved;
        float rockVeins=exp(-abs(noise(point*.38+12.)-.48)*65.);
        float shore=(1.-smoothstep(.03,.20,abs(base.g-base.r)))*smoothstep(.2,.4,base.r)*(1.-stone);
        col+=nearDetail*(1.-info.b)*(foliage*leaves*vec3(.055,.078,.025)-stone*rockVeins*vec3(.025,.022,.018)
             +shore*(noise(point*1.1+45.)-.5)*resolved*vec3(.035,.031,.018));
        dx+=closeDetail*(grass*fibers*.035+foliage*leaves*.10);
        dy+=closeDetail*stone*(noise(point*1.3)-.5)*.06;
    }
    if(surfaceMode&&nearDetail>.001&&base.a<.001){
        float material=info.a*255.;
        vec2 local=texture(flowMap,p).rg;
        float objectInterior=1.-smoothstep(.05,.35,abs(material-floor(material+.5)));
        float nearAmount=nearDetail*objectInterior*(1.-info.b);
        if(abs(material-2.)<.35||abs(material-3.)<.35){
            // Subpixel windows on the shaded front, and small rooftop vents.
            float aa=max(fwidth(local.x),.008);
            float windows=1.-smoothstep(.17,.17+aa*3.,abs(fract(local.x*4.)-.5));
            float facade=smoothstep(.70,.83,local.y)*(1.-smoothstep(.95,1.,local.y));
            float vent=(1.-smoothstep(.07,.07+aa,abs(local.x-.30)))*(1.-smoothstep(.06,.06+fwidth(local.y),abs(local.y-.30)));
            col=mix(col,vec3(.20,.29,.30),nearAmount*(windows*facade*.35+vent*.20));
        }else if(abs(material-4.)<.35||abs(material-5.)<.35){
            float neutral=1.-smoothstep(.02,.10,abs(base.r-base.g));
            float roof=neutral*smoothstep(.25,.42,base.b)*(1.-smoothstep(.12,.6,length(vec2(dx,dy))));
            float aa=max(fwidth(local.y*28.),.015);
            float seam=(1.-smoothstep(.055,.055+aa,abs(fract(local.y*28.)-.5)))*max(0.,1.-aa);
            col-=nearAmount*roof*seam*.045;
        }
    }
    vec3 normal=normalize(vec3(-dx,-dy,1));
    if(lighting) {
        vec2 shadow=texture(shadowMap,surfaceMode?vec2(p.x,1.-p.y):p).rg;
        float shade=(.48+max(dot(normal,sun),0.)*.83)*mix(.59,1.,shadow.r)*(1.-shadow.g*.12);
        col*=mix(shade,1.,base.a);
        col+=vec3(.025,.025,.009)*max(dot(normal,sun),0.)*(1.-base.a);
    }
    if(base.a>.01) {
        vec2 world=p*worldSize+(surfaceMode?worldOffset:vec2(0));
        // Sum long, low-contrast swells. Multiplying fine sines made the old dotted grid.
        float sea1=sin(dot(world,vec2(.085,.035))-seconds*.65+noise(world*.008)*1.1);
        float sea2=sin(dot(world,vec2(-.031,.057))-seconds*.42);
        float seaRipples=sea1*.65+sea2*.35;
        vec2 river=texture(flowMap,p).rg;
        vec2 advected=vec2(river.x*.095,(river.y-seconds*15.)*.045);
        float riverPhase=river.y*.18-seconds*2.7+sin(river.x*.16)*.5;
        float antialias=1.-smoothstep(.8,2.4,fwidth(riverPhase));
        float stream=sin(riverPhase)*.55+(fbm(advected)-.5)*.8;
        float ripple=mix(seaRipples,stream*antialias,info.r);
        col+=mix(vec3(.009,.017,.018),vec3(.028,.052,.059),info.r)*ripple*base.a;
        // Stretched gentle wave crests, no pin-point specular flashes.
        col+=vec3(.008,.012,.012)*smoothstep(.72,1.,ripple)*base.a;
    }
    bool playable=true;
    if(surfaceMode&&mapSize>0){vec2 point=worldOffset+original*worldSize;int row=int(round(point.y/57.));float nearest=1e30;ivec2 cell=ivec2(-1);
        for(int r=row-1;r<=row+1;r++){int q=int(round(point.x/(sqrt(3.)*38.)-.5*float(r&1)));vec2 d=point-vec2((float(q)+.5*float(r&1))*sqrt(3.)*38.,float(r)*57.);if(dot(d,d)<nearest){nearest=dot(d,d);cell=ivec2(q,r);}}
        playable=all(greaterThanEqual(cell,ivec2(0)))&&all(lessThan(cell,ivec2(mapSize)));
    }
    if(showGrid&&playable){
        float grid=texture(gridMap,p).r;
        if(surfaceMode&&closeDetail>.001){
            vec2 point=worldOffset+p*worldSize;int row=int(round(point.y/57.));vec2 delta=vec2(0);float nearest=1e30;
            for(int r=row-1;r<=row+1;r++){int q=int(round(point.x/(sqrt(3.)*38.)-.5*float(r&1)));vec2 d=point-vec2((float(q)+.5*float(r&1))*sqrt(3.)*38.,float(r)*57.);if(dot(d,d)<nearest){nearest=dot(d,d);delta=abs(d);}}
            float edge=abs(sqrt(3.)*19.-max(delta.x,.5*delta.x+sqrt(3.)*.5*delta.y));
            float width=.65/max(pixelsPerTexel,1.),aa=max(fwidth(edge),.03);
            grid=mix(grid,(1.-smoothstep(width-aa,width+aa,edge))*.59,closeDetail);
        }
        col=mix(col,vec3(.04,.08,.07),grid*.25);
    }

    if(surfaceMode){
        // Simultaneous hits share one ground mark. Repeated multiplication of
        // the already darkened terrain made a salvo turn its entire hex black.
        vec3 darkening=vec3(0),rimLight=vec3(0);
        for(int i=0;i<eventCount;i++){
            vec3 delta=eventDecal(col,p,eventPosition[i],eventAges[i],int(eventKinds[i]),base.a)-col;
            darkening=min(darkening,delta);rimLight=max(rimLight,delta);
        }
        col+=darkening+rimLight;
    }
    else col=eventDecal(col,p,impact,effectAge,effect,base.a);

    // Sample the separately rendered world-space history, never an aircraft-attached sprite.
    if(surfaceMode&&useAirLayers){
        vec2 aircraftUV=(worldOffset+p*worldSize-airOrigin)/airSize;
        if(all(greaterThanEqual(aircraftUV,vec2(0)))&&all(lessThanEqual(aircraftUV,vec2(1)))){
            vec2 sampleUV=vec2(aircraftUV.x,1.-aircraftUV.y);
            col=mix(col,vec3(.87,.90,.88),min(texture(airTrailScreen,sampleUV).r,.48));
            vec4 jet=texture(airPlaneScreen,sampleUV);col=col*(1.-jet.a)+jet.rgb;
        }
    }else if(!surfaceMode)col=mix(col,vec3(.87,.90,.88),min(texture(trailMap,p).r,.48));
    for(int i=0;i<(surfaceMode?0:2);i++) {
        vec2 center=flight(seconds,i);
        vec2 forward=normalize((flight(seconds+.02,i)-flight(seconds-.02,i))*worldSize);
        vec2 offset=-sun.xy*14./worldSize;
        float shadow=aircraft(p,center+offset,forward,45.).a;
        shadow+=aircraft(p+texel*1.2,center+offset,forward,45.).a;
        col*=1.-shadow*.12;
        vec4 jet=aircraft(p,center,forward,45.);
        col=mix(col,jet.rgb,jet.a);
    }

    if(surfaceMode){for(int i=0;i<eventCount;i++)col=eventCloud(col,p,original,eventPosition[i],eventAges[i],int(eventKinds[i]),sun*vec3(1,-1,1));}
    else col=eventCloud(col,p,original,impact,effectAge,effect,sun);
    col=mix(col,vec3(.46,.57,.60),smoothstep(25.,150.,z)*.10);
    if(weather) {
        float cloud=fbm(p*8.+vec2(seconds*.015,0));
        col*=.77+cloud*.17;
        vec2 rainCoord=screen*vec2(200.,120.);
        rainCoord.x+=rainCoord.y*.4;
        vec2 cell=floor(rainCoord);
        float streak=pow(max(0.,1.-abs(fract(rainCoord.x)-.5)*2.),15.);
        streak*=pow(max(0.,sin(rainCoord.y*2.-seconds*20.+hash(cell)*6.)),12.);
        col+=vec3(.14,.18,.20)*streak*.6;
    }
    if(any(lessThan(p,vec2(0)))||any(greaterThan(p,vec2(1)))) col=vec3(.035,.06,.075);
    if(surfaceMode&&mapSize>0){vec2 point=worldOffset+original*worldSize,low=vec2(-33,-38),high=vec2((float(mapSize)-.5)*sqrt(3.)*38.+33.,float(mapSize-1)*57.+38.);float distance=max(max(low.x-point.x,low.y-point.y),max(point.x-high.x,point.y-high.y));col=mix(col,vec3(.0706,.0941,.1216),smoothstep(300.,420.,distance));}
    vec4 hud=surfaceMode?vec4(0):texture(hudMap,screen);
    fragColor=vec4(mix(col,hud.rgb,hud.a),1);
}
