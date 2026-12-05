#version 330
uniform sampler2D heightMap;
uniform vec2 worldSize;
uniform float sunAngle;
in vec2 uv;
out vec2 shadow;
float h(vec2 p) { return texture(heightMap,p).r; }
void main() {
    vec2 p=uv;
    vec2 texel=1./worldSize;
    vec3 sun=normalize(vec3(-cos(sunAngle),-sin(sunAngle),.85));
    float z=h(p), visibility=1.;
    // Contiguous steps fill the silhouette; sparse quadratic steps caused dotted shadows.
    for(int i=1;i<=72;i++) {
        float distance=float(i)*2.;
        float obstruction=h(p+sun.xy*distance*texel)-z-sun.z*distance;
        visibility=min(visibility,1.-smoothstep(.6,3.8,obstruction));
    }
    float ao=clamp((h(p+texel*vec2(4,0))+h(p-texel*vec2(4,0))+
                   h(p+texel*vec2(0,4))+h(p-texel*vec2(0,4)))*.25-z,0.,4.);
    shadow=vec2(visibility,ao*.25);
}
