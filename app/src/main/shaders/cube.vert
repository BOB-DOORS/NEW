#version 450

layout(set=0,binding=1) uniform SceneData {
    mat4 viewProjection;
    mat4 cubeModel;
    mat4 lightViewProjection;
    vec4 cameraPosition;
} scene;
layout(push_constant) uniform ObjectData { uint modelIndex; } objectData;
layout(location=0) in vec3 inPosition;
layout(location=1) in vec3 inNormal;
layout(location=2) in vec3 inColor;
layout(location=3) in vec2 inMaterial;
layout(location=0) out vec3 worldNormal;
layout(location=1) out vec3 baseColor;
layout(location=2) out vec3 worldPosition;
layout(location=3) out vec4 shadowPosition;
layout(location=4) out vec3 cameraPosition;
layout(location=5) out vec2 materialParams;

void main() {
    mat4 model = objectData.modelIndex == 0u ? scene.cubeModel : mat4(1.0);
    vec4 world = model * vec4(inPosition,1.0);
    mat3 normalMatrix = transpose(inverse(mat3(model)));
    worldPosition = world.xyz;
    worldNormal = normalize(normalMatrix * inNormal);
    baseColor = inColor;
    shadowPosition = scene.lightViewProjection * world;
    cameraPosition = scene.cameraPosition.xyz;
    materialParams = inMaterial;
    gl_Position = scene.viewProjection * world;
}
