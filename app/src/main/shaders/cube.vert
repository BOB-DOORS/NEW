#version 450
layout(push_constant) uniform DrawConstants { mat4 mvp; mat4 model; } drawData;
layout(location=0) in vec3 inPosition;
layout(location=1) in vec3 inNormal;
layout(location=2) in vec3 inColor;
layout(location=0) out vec3 worldNormal;
layout(location=1) out vec3 baseColor;
layout(location=2) out vec3 worldPosition;
void main() {
    vec4 world=drawData.model*vec4(inPosition,1.0);
    worldPosition=world.xyz;
    worldNormal=normalize(mat3(drawData.model)*inNormal);
    baseColor=inColor;
    gl_Position=drawData.mvp*vec4(inPosition,1.0);
}
