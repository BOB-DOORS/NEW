#version 450
layout(location=0) out vec4 outShadow;
void main() {
    outShadow=vec4(gl_FragCoord.z,1.0,0.0,1.0);
}
