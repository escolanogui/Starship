// One instance per slice of a 3D target; layer.gs routes it.
flat out int vLayer;
void main() { vLayer = gl_InstanceID; gl_Position = vec4(vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0), 0.0, 1.0); }
