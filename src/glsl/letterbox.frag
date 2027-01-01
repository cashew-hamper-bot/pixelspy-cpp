#version 410
in vec2 uv;
uniform sampler2D tex;
out vec4 color;
void main(){ color = texture(tex, vec2(uv.x, 1.0-uv.y)); }
