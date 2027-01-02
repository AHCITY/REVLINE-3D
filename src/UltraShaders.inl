// GLSL 1.20. The display lists pass a surface role in texcoord.x and unlit pigment in color.
const char* bodyShader=R"glsl(
vec3 specular(vec3 N,vec3 V,vec3 L,vec3 F0,float rough){
    vec3 H=normalize(L+V);
    float nl=sat(dot(N,L)),nv=max(.045,dot(N,V)),nh=sat(dot(N,H));
    float a=rough*rough,k=a*.5, d=nh*nh*(a*a-1.)+1.;
    float vis=1./(4.*mix(nv,1.,k)*mix(nl,1.,k));
    return mix(F0,vec3(1.),pow5(1.-sat(dot(V,H))))*(nl*vis*a*a/(3.14159*d*d));
}
vec3 env(vec3 R,float r){
    vec3 horizon=gl_Fog.color.rgb;
    vec3 zenith=mix(mix(vec3(.255,.322,.498),vec3(.043,.082,.165),frame.x),
                     vec3(.133,.188,.275),frame.y);
    vec3 sky=mix(horizon,zenith,smoothstep(.02,.84,R.y));
    float skyline=.035+frame.z*(.26+.11*sin(11.*R.x+8.*R.z));
    float city=1.-smoothstep(skyline-r*.3,skyline+r*.3,R.y);
    vec3 ground=mix(vec3(.14,.16,.19),vec3(.055,.07,.09),frame.x);
    vec3 refl=mix(sky,ground,city)*(.36+.64*light.w);
    return mix(refl*refl,horizon*horizon*.41,r*r);
}
void main(){
    vec3 V=normalize(-eye)*mat3(view);
    vec3 N=normalize(normal)*mat3(view);
    if(dot(N,V)<0.)N=-N;
    float role=uv.x;
    bool enamel=abs(role-1.)<.1,glass=abs(role-2.)<.1;
    bool alloy=abs(role-3.)<.1, rubber=abs(role-4.)<.1;
    vec3 c=enamel?paint.rgb:alloy?trim.rgb:albedo.rgb;
    if(role>4.9){gl_FragColor=vec4(fogged(c),1.);return;}
    float metal=enamel?paint.a:(alloy?.74:0.);
    float r=enamel?params.x:glass?.15:alloy?.29:rubber?.85:.57;
    float clear=enamel?params.y:glass?1.:alloy?.17:.04;
    float wet=frame.y*light.w;
    r=max(.13,r-wet*.07);
    vec3 S=normalize(vec3(-.245,.126-.062*frame.x,-1.018));
    float sunshine=light.w*(1.-smoothstep(.32,.8,frame.x))*(1.-frame.y);
    vec3 lamp=light.xyz-(eye-view[3].xyz)*mat3(view);
    float lampPower=tint.w*frame.x*112./max(38.,dot(lamp,lamp));
    vec3 L=normalize(lamp);
    vec3 base=c*c;
    float ao=1.;
    if(pbrEnabled&&!glass){
        // Bind in object space, so highlights respond to lighting and steering
        // while metallic pigment and the normal pattern follow each panel.
        vec2 panel=pbrUV(position,partNormal)*(alloy?vec2(.88,3.8):vec2(1.35));
        vec4 relief=texture2D(pbrNormal,panel);
        vec3 orm=rvORM(panel).rgb;
        N=pbrBump(N,eye*mat3(view),panel,(relief.xy*2.-1.)*(rubber?.48:alloy?.21:.095));
        float flake=relief.a-.5;
        base*=1.+flake*(metal*.64+.06);
        metal=clamp(metal*orm.b/.74,0.,1.);
        r=clamp(r+(orm.g-.57)*(rubber?.93:.62),.14,.95);
        ao=orm.r;
    }else if(enamel&&metal>.05){
        vec2 panel=vec2(position.x+position.z*.73,position.y+position.z*.41-position.x*.22);
        float grainValue=noiseAt(panel*2.3)-.5;
        base*=1.+grainValue*metal*.56;
        r=clamp(r+grainValue*metal*.14,.14,.65);
    }
    float nv=sat(dot(N,V)), coat=clear*(.04+.96*pow5(1.-nv));
    vec3 F0=mix(vec3(.037),base,metal);
    vec3 sky=env(reflect(-V,N),r);
    vec3 warm=vec3(1.,.81,.60), bulbs=tint.rgb;
    vec3 direct=sunshine*warm, local=bulbs*lampPower;
    vec3 diffuse=mix(vec3(.86,.84,.87),vec3(.23,.26,.33),frame.x)
        *(.77+.32*N.y)*(.56+.44*light.w);
    if(enamel)diffuse*=1.17+.18*sat(position.y);
    diffuse*=ao;
    diffuse+=direct*sat(dot(N,S))*.62+local*sat(dot(N,L))*.47;
    float beam=params.z*sat(1.48-position.y)*sat(dot(N,vec3(0.,0.,1.)));
    diffuse+=beam*vec3(.75,.77,.72);
    vec3 body=base*diffuse*(1.-.63*metal);
    body+=sky*mix(F0,vec3(1.),pow5(1.-nv))*(1.-.68*r)*ao;
    body+=.31*(direct*specular(N,V,S,F0,r)+local*specular(N,V,L,F0,r));
    if(glass){
        float band=smoothstep(.64,1.48,position.y);
        body=vec3(.002,.006,.011)+sky*(.06+.47*band);
    }
    float rc=mix(.21,.14,wet);
    vec3 glaze=env(reflect(-V,N),rc)*coat;
    glaze+=.25*clear*(direct*specular(N,V,S,vec3(.04),rc)+local*specular(N,V,L,vec3(.04),rc));
    vec3 lit=body*(1.-coat)+glaze;
    if(rvCount>0.)lit+=rvStudio(normalize(normal)*sign(dot(normal,-eye)),base,F0,r,metal);
    // Preserve paint saturation below the shoulder and roll off bright highlights.
    vec3 result=sqrt(max(vec3(0.),lit/(1.+.56*max(vec3(0.),lit-.54))));
    gl_FragColor=vec4(fogged(mix(c*trim.a,result,params.w)),1.);
}
)glsl";

// Sector lists use the up normal for pavement and x for non-instanced box
// and pane IDs. Both prop paths share lighting and preserve emissive colors.
const char* sceneryShader=R"glsl(
void main(){
    vec3 c=albedo.rgb;
    if(partNormal.y>.9){
        c*=texture2D(grain,uv).r;
        // Original coordinates span 32 periods per 80 m sector. Both map
        // frequencies below repeat at sector boundaries, including on bends.
        vec2 tile=uv*vec2(1.3888889,1.25);
        vec4 stone=texture2D(pbrNormal,tile);
        vec4 orm=rvORM(tile);
        float macro=texture2D(pbrORM,uv*vec2(.148,.0625)).a;
        float water=frame.y*smoothstep(.05,.76,1.-macro);
        vec3 v=normalize(viewer-position);
        vec3 n=pbrBump(vec3(0.,1.,0.),position,tile,(stone.xy*2.-1.)*(.5-.39*water));
        float r=clamp(orm.g-.38*water,.28,.93);
        vec3 l=normalize(vec3(-.245,.126,-1.018));
        float day=(1.-frame.x)*(1.-frame.y);
        float nv=sat(dot(v,n));
        float fresnel=.04+.96*pow5(1.-nv);
        vec3 spec=pbrDirect(n,v,l,vec3(.04),r);
        float pigment=.55+.68*stone.a+.27*macro;
        vec3 linear=c*c*pigment*(1.-.2*water);
        vec3 ambient=linear*orm.r;
        vec3 direct=day*(linear*.39*sat(dot(n,l))+.09*min(spec,vec3(.48)));
        vec3 sky=gl_Fog.color.rgb;
        vec3 environment=sky*sky*fresnel*(1.-r)*(.077+.17*water)*orm.r;
        vec3 result=sqrt(max(ambient+direct+environment,vec3(0.)));
        c=mix(result,c,smoothstep(65.,145.,-eye.z));
    }else if(partNormal.x>.5&&-eye.z<145.&&max(c.r,max(c.g,c.b))<.69){
        vec3 n=normalize(cross(dFdx(position),dFdy(position)));
        vec3 shaded=pbrProp(c,position,n,viewer,partNormal.x>1.5?.26:.085,frame.x,frame.y);
        c=mix(shaded,c,smoothstep(100.,145.,-eye.z));
    }
    gl_FragColor=vec4(fogged(c),albedo.a);
}
)glsl";

// Vehicle-local receiver. No history, screen copies or per-light depth maps.
const char* groundShader=R"glsl(
float rounded(vec2 p,vec2 halfSize,float soft){
    vec2 d=abs(p)-halfSize+vec2(.31);
    float edge=length(max(d,vec2(0.)))+min(max(d.x,d.y),0.)-.31;
    return 1.-smoothstep(-soft,soft,edge);
}
float tail(vec2 p,vec3 bulb,vec2 uvRoad,float water){
    vec2 delta=viewer.xz-bulb.xz;
    float dist=length(delta);
    vec2 dir=delta/max(.001,dist);
    float height=max(.025,bulb.y);
    vec2 center=bulb.xz+delta*(height/(height+max(.08,viewer.y)));
    vec2 q=p-center;
    float ripple=(noiseAt(uvRoad*vec2(.43,.87))-.5);
    float along=dot(q,dir);
    float across=dot(q,vec2(dir.y,-dir.x))+.17*ripple;
    float rough=.19-.1*water;
    float span=clamp(.48+dist*rough,.5,6.);
    vec2 u=vec2(across/(.155+rough+.007*dist),along/span);
    float fresnel=.24+.76*pow5(1.-abs(viewer.y)/sqrt(.001+dist*dist+viewer.y*viewer.y));
    float spread=1./(1.+dot(u,u)*2.4);
    return smoothstep(.02,.26,dir.y)*spread*spread*(.36+.64*water)*(.84+.32*ripple)*fresnel;
}
void main(){
    vec2 p=position.xz;
    float edge=extra.x+dot(p,extra.zw);
    float road=1.-smoothstep(8.48,8.73,abs(edge));
    if(uv.x>.5) {
        vec2 coords=vec2(edge,extra.y-dot(p,trim.xy));
        float water=pooling(coords);
        float marking=1.-smoothstep(.05,.12,abs(mod(edge+1.75,3.5)-1.75));
        float glow=tail(p,params.xyz,coords,water)
                  +tail(p,light.xyz,coords,water);
        gl_FragColor=vec4(tint.rgb,sat(glow*tint.w)*road*(1.-.25*marking)*(1.-haze()));
    } else {
        vec2 axle=vec2(abs(p.x)-params.x,min(abs(p.y-params.y),abs(p.y-params.z)));
        vec2 contact=axle*vec2(4.7,3.55);
        float contactWeight=1.-smoothstep(.34,1.56,dot(contact,contact));
        float under=rounded(p,vec2(.88,2.02),.38+light.z);
        float core=rounded(p,vec2(.73,1.82),.21+light.z);
        float t=sat(dot(p,paint.xy)/max(.01,dot(paint.xy,paint.xy)));
        float castShadow=rounded(p-paint.xy*t,vec2(.87,1.98),.14+t*paint.z+light.z);
        float occlusion=max(max(under*.62,core*.76),castShadow*paint.w);
        occlusion=mix(occlusion,.94,contactWeight*light.x);
        gl_FragColor=vec4(.013,.017,.024,occlusion*road*light.y);
    }
}
)glsl";
