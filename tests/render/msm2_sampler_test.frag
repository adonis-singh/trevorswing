#version 460
layout(set=2,binding=0) uniform texture3D sourceImage;
layout(set=3,binding=0) uniform sampler sourceSampler;
layout(push_constant) uniform Args { uint implicitLod; } args;
layout(location=0) out vec4 colour;
void main() {
    if(args.implicitLod!=0) {
        colour=texture(sampler3D(sourceImage,sourceSampler),vec3(gl_FragCoord.xy/8.0,0.4375));
    } else {
        const float coordinates[8]=float[8](-1.625,-1.125,-0.625,-0.125,0.125,0.625,1.125,1.625);
        uvec2 p=uvec2(gl_FragCoord.xy);
        colour=textureLod(sampler3D(sourceImage,sourceSampler),
                         vec3(coordinates[p.x%8],coordinates[p.y%8],coordinates[(p.x+p.y)%8]),0.0);
    }
}
