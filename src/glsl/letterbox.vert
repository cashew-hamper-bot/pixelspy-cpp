#version 410
layout(location=0) in vec2 pos;
uniform vec2 view_scale;
uniform vec2 view_offset;
out vec2 uv;
void main(){ uv = pos*0.5+0.5;
  gl_Position = vec4(pos*view_scale + view_offset, 0.0, 1.0); }
