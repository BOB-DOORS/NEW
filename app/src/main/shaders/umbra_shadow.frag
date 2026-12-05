#version 450

layout(location=0) out vec2 outShadow;

void main() {
    float depth=gl_FragCoord.z;
    float dx=dFdx(depth);
    float dy=dFdy(depth);
    float variance=0.25*(dx*dx+dy*dy);
    outShadow=vec2(depth,depth*depth+variance);
}
