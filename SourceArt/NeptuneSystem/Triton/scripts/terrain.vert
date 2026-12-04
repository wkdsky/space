#version 300 es
precision highp float;
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aN;
layout(location=2) in vec2 aUV;
uniform mat4 VP, lightVP;
out vec3 pos, norm;
out vec2 uv;
out vec4 shadowPoint;
void main(){
    pos = aPos;
    norm = aN;
    uv = aUV;
    shadowPoint = lightVP * vec4(pos,1.0);
    gl_Position = VP * vec4(pos,1.0);
}
