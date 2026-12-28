layout(location = 0) in vec3 aPos;
uniform vec4 uBox;      // half width, top, bottom (m along the axis)
uniform mat4 uModel;    // plume frame: origin at the nozzle plane, -Y downstream
out vec3 wp;
void main() {
    vec3 p = vec3(aPos.x * uBox.x, mix(uBox.z, uBox.y, aPos.y * 0.5 + 0.5), aPos.z * uBox.x);
    wp = (uModel * vec4(p, 1.0)).xyz; gl_Position = uVP * vec4(wp, 1.0);
}
