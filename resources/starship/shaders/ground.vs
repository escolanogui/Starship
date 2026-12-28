layout(location = 0) in vec3 aPos;
out vec3 wp;
void main() {
    float v; wp = vec3(aPos.x, 0.0, aPos.z); wp.y = max(terrain(wp.xz, v), WATER_Y);
    gl_Position = uVP * vec4(wp, 1.0);
}
