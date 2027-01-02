// Desktop GLSL compatibility profile. The renderer writes display RGB, so
// convert light to linear values before convolution and composite once.
constexpr auto screenVertex=R"(
#version 120
varying vec2 uv;
void main(){
    gl_Position=gl_Vertex;
    uv=gl_Vertex.xy*.5+.5;
}
)";
constexpr auto common=R"(
#version 120
varying vec2 uv;
uniform sampler2D image, second, third, fogMap, zMap;
uniform vec4 texel, weather, flags, sun;
uniform vec4 lamps[6];
float depthAt(vec2 st){
    float z=texture2D(zMap,st).r;
    return .085/(1.-z*(1.-.085/2100.));
}
)";
constexpr auto extract=R"(
vec3 bright(vec2 st){
    vec3 c=texture2D(image,st).rgb;
    float peak=max(c.r,max(c.g,c.b));
    float red=smoothstep(.21,.58,c.r-max(c.g,c.b));
    // Soft threshold retains saturated brake lights with low perceived luma.
    float t=mix(.84,.67,weather.x)-.15*red;
    float energy=smoothstep(t-.09,t+.10,peak);
    // Avoid blooming broad mid-bright panels under daylight exposure.
    float neutral=smoothstep(.72,.97,peak);
    return c*c*energy*mix(neutral,1.,max(red,weather.x));
}
void main(){
    vec2 d=texel.xy*.5;
    vec3 l=bright(uv+d)+bright(uv-d)+bright(uv+vec2(-d.x,d.y))+bright(uv+vec2(d.x,-d.y));
    gl_FragColor=vec4(l*.25,1.);
}
)";
constexpr auto blur=R"(
void main(){
    // Bilinear paired taps. Two offset scales preserve a tight core and a wide tail.
    vec2 d=texel.xy;
    vec3 c=texture2D(image,uv).rgb*.227027;
    c+=(texture2D(image,uv+d*1.384615).rgb+texture2D(image,uv-d*1.384615).rgb)*.316216;
    c+=(texture2D(image,uv+d*3.230769).rgb+texture2D(image,uv-d*3.230769).rgb)*.070270;
    gl_FragColor=vec4(c,1.);
}
)";
constexpr auto scatter=R"(
void main(){
    float z=depthAt(uv);
    vec3 eyeRay=vec3((uv*2.-1.)*texel.zw,-1.);
    float rayLength=length(eyeRay);
    vec3 ray=eyeRay/rayLength;
    float limit=min(z*rayLength,360.);
    float density=weather.z*(.0012+.0055*weather.y);
    float haze=1.-exp(-density*limit);
    vec3 light=mix(vec3(.19,.21,.25),vec3(.105,.145,.195),weather.x)*haze;
    if(sun.z>.001) {
        // Visibility along the ray to the projected disc. Only far-depth sky
        // contributes. A near receiver limits the length of the scattering path.
        // The mountain backdrop is drawn without depth writes. Use a
        // filtered disk sample as well as depth to avoid shafts through it.
        vec2 radius=vec2(.006)/max(texel.zw,vec2(.1));
        vec3 disk=texture2D(image,sun.xy+radius).rgb+texture2D(image,sun.xy-radius).rgb;
        disk+=texture2D(image,sun.xy+vec2(radius.x,-radius.y)).rgb;
        disk+=texture2D(image,sun.xy+vec2(-radius.x,radius.y)).rgb;
        float source=smoothstep(.43,.83,dot(disk,vec3(.09,.13,.03)));
        vec2 toward=sun.xy-uv;
        vec2 p=uv;
        float visible=0.;
        for(int j=0;j<16;j++){
            p+=toward*.0625;
            visible+=smoothstep(.99981,.99996,texture2D(zMap,p).r);
        }
        float angle=length(toward*texel.zw);
        float phase=1./(1.+18.*angle*angle);
        light+=vec3(1.,.78,.52)*sun.z*source*phase*visible*.0625*(1.-exp(-.019*limit))*.255;
    }
    // Integrate six local downlights analytically along a finite eye ray.
    // The soft density kernel vanishes at 5.8 m. The visible surface clips
    // the interval so light behind a car cannot bleed through its silhouette.
    for(int i=0;i<6;i++){
        if(float(i)>=weather.w) break;
        vec3 lamp=lamps[i].xyz;
        float t=dot(ray,lamp);
        float d2=max(0.,dot(lamp,lamp)-t*t);
        float reach=33.64-d2;
        if(reach<=0.)continue;
        float r=sqrt(reach);
        float a=max(-t,-r), b=min(limit-t,r);
        if(b<=a)continue;
        float integral=(b-a)*(reach-(a*a+a*b+b*b)/3.)/33.64;
        vec3 color=lamps[i].w<0.?vec3(.49,.82,1.):vec3(1.,.68,.36);
        light+=color*integral*sun.w*abs(lamps[i].w)*(.014+.025*weather.y)*exp(-density*max(t,0.));
    }
    gl_FragColor=vec4(light,min(z/300.,1.));
}
)";
constexpr auto composite=R"(
void main(){
    vec3 base=texture2D(image,uv).rgb;
    vec3 c=base*base;
    if(flags.x>.5){
        vec3 halo=texture2D(second,uv).rgb*.60+texture2D(third,uv).rgb*.40;
        // Keep the source peak and use its remaining headroom.
        c+=weather.z*halo*(.065+.23*weather.x+.04*weather.y)*(1.-c);
    }
    if(flags.y>.5){
        float z=depthAt(uv);
        vec4 mist=texture2D(fogMap,uv);
        float confidence=1.-smoothstep(.025,.32,abs(mist.a*300.-min(z,300.))/max(4.,z));
        // Near-black sky stays black: no haze is added at sky depth.
        confidence*=mix(1.,smoothstep(.002,.04,dot(base,vec3(.333))),step(1500.,z));
        float opacity=(1.-exp(-min(z,300.)*weather.w*(.0012+.0055*weather.y)))*.28;
        c=mix(c,c*(1.-opacity)+mist.rgb*.28,confidence);
    }
    if(flags.z>.5){
        // RV_BEGIN_GRADE
        // Modest display-referred exposure and luminance contrast, soft
        // shoulder, neutral highlights. Keep black at black.
        float y=dot(c,vec3(.2126,.7152,.0722));
        float mid=1.-smoothstep(.1,.86,y);
        vec3 balance=mix(vec3(1.025,1.,.975),vec3(.995,1.005,1.028),weather.x);
        c*=mix(vec3(1.),balance,mid);
        c*=1.+mid*(.045+.055*weather.x+.061*weather.y);
        c*=1.+.065*(1.-y)*(2.*smoothstep(.007,.27,y)-1.);
        float peak=max(max(c.r,c.g),c.b);
        float shoulder=max(0.,peak-.84);
        c*=1.-(shoulder*shoulder)/max(.001,peak*(.16+shoulder));
        // RV_END_GRADE
    }
    gl_FragColor=vec4(sqrt(max(vec3(0.),c)),1.);
}
)";
constexpr auto roadVertex=R"(
#version 120
varying vec2 uv;
varying vec2 distWet;
void main(){
    gl_Position=ftransform();
    uv=gl_MultiTexCoord0.xy;
    distWet=vec2(gl_Position.w,gl_Color.r);
}
)";
constexpr auto roadFrag=R"(
varying vec2 distWet;
void main(){
    vec2 st=(gl_FragCoord.xy-texel.xy)*texel.zw;
    if(weather.y<0.){
        vec2 r=vec2(.002,.009)*weather.x;
        vec4 car=texture2D(image,st)*.4;
        car+=(texture2D(image,st+r)+texture2D(image,st-r))*.2;
        car+=(texture2D(image,st+vec2(-r.x,r.y))+texture2D(image,st+vec2(r.x,-r.y)))*.1;
        float mask=1.-smoothstep(.83,1.,length(uv));
        gl_FragColor=vec4(car.rgb/max(.01,car.a),car.a*mask*weather.w);
        return;
    }
    // Use stable road coordinates, avoiding viewport-locked noise at speed.
    vec2 grain=texture2D(second,uv*vec2(.018,.064)).rg-.5;
    float patches=texture2D(second,uv*vec2(.002,.001)).r;
    float amount=smoothstep(.055,.76,weather.y*distWet.y);
    vec2 radius=vec2(.00125,.0054)*(.7+patches);
    st+=radius*grain*1.8;
    vec3 mirror=texture2D(image,st).rgb*.4;
    mirror+=texture2D(image,st+radius).rgb*.2;
    mirror+=texture2D(image,st-radius).rgb*.2;
    mirror+=texture2D(image,st+vec2(0.,radius.y*2.)).rgb*.1;
    mirror+=texture2D(image,st-vec2(0.,radius.y*2.)).rgb*.1;
    float grazing=pow(clamp(1.-weather.z/max(.12,distWet.x),0.,1.),5.);
    float edge=min(min(st.x,1.-st.x),min(st.y,1.-st.y));
    float fade=(1.-smoothstep(70.,155.,distWet.x))*smoothstep(0.,.021,edge);
    float shoulder=1.-smoothstep(7.,8.65,abs(uv.x));
    gl_FragColor=vec4(mirror,weather.w*fade*shoulder*amount*(.16+.43*grazing)*(.65+.64*patches));
}
)" ;
