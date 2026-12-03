#version 450

layout(location = 0) out vec3 fragmentColor;
layout(location = 1) flat out int primitiveId;
layout(location = 2) out vec2 trianglePosition;

const vec2 positions[3] = vec2[](
    vec2(-0.19, -0.18),
    vec2( 0.19, -0.18),
    vec2( 0.00,  0.19)
);

const vec3 vertexColors[3] = vec3[](
    vec3(0.0, 0.8, 0.0),
    vec3(0.0, 0.8, 0.0),
    vec3(0.0, 0.8, 0.0)
);

void main() {
    int column = gl_InstanceIndex % 4;
    int row = gl_InstanceIndex / 4;
    float centerX = -0.75 + float(column) * 0.5;
    float centerY = 0.75 - float(row) * 0.5;

    vec2 position = positions[gl_VertexIndex];
    gl_Position = vec4(position + vec2(centerX, centerY), 0.0, 1.0);
    fragmentColor = vertexColors[gl_VertexIndex];
    primitiveId = gl_InstanceIndex;
    trianglePosition = position;
}
