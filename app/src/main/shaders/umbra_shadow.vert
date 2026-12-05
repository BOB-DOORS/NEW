#version 450
layout(push_constant) uniform LightData { mat4 lightMvp; } lightData;
layout(location=0) in vec3 inPosition;
void main() {
    gl_Position=lightData.lightMvp*vec4(inPosition,1.0);
}
