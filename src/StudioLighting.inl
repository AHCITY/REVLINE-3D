// All vectors share eye space, including the car material pass.
const char* studioLibrary=R"glsl(
uniform float rvCount;
uniform vec4 rvPos[4],rvDir[4],rvEnergy[4];
vec3 rvStudio(vec3 n,vec3 base,vec3 f0,float rough,float metal){
    vec3 sum=vec3(0.),v=normalize(-eye);
    for(int i=0;i<4;++i){
        if(float(i)>=rvCount)break;
        float type=rvPos[i].w;
        vec3 delta=rvPos[i].xyz-eye;
        vec3 axis=rvDir[i].xyz/max(length(rvDir[i].xyz),.0001);
        float d2=max(dot(delta,delta),.0001);
        vec3 l=type<.5?-axis:delta*inversesqrt(d2);
        float power=type<.5?1.:1./(1.+d2);
        float r=rough;
        if(type>2.5){
            // Finite emitter approximation: broaden the highlight with apparent size.
            power*=max(0.,dot(-l,axis));
            r=min(1.,r+.32*rvDir[i].w*inversesqrt(d2));
        }else if(type>1.5){
            float cone=rvDir[i].w;
            power*=smoothstep(cone,min(1.,cone+.08),dot(-l,axis));
        }
        vec3 diffuse=base*(1.-metal)*max(dot(n,l),0.)*.31831;
        sum+=rvEnergy[i].rgb*(rvEnergy[i].w*power)*(diffuse+pbrDirect(n,v,l,f0,r));
    }
    return sum;
}
)glsl";
const char* studioShader=R"glsl(
void main(){
    vec4 c=albedo;
    if(params.w>0.)c*=texture2D(grain,uv/params.w);
    vec3 n=normalize(cross(dFdx(eye),dFdy(eye)));
    vec3 base=c.rgb*c.rgb;
    vec3 lightSum=base*params.z+rvStudio(n,base,mix(vec3(.04),base,params.y),params.x,params.y);
    gl_FragColor=vec4(studioGlow>.5?c.rgb:sqrt(max(lightSum,vec3(0.))),c.a);
}
)glsl";
