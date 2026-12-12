struct Vertex {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(flat) direction: vec2f,
}
@vertex fn vs(@builtin(vertex_index) i:u32, @builtin(instance_index) frame:u32) -> Vertex {
    let p = vec2f(f32((i<<1u)&2u), f32(i&2u))*2.0 - 1.0;
    let t = f32(frame) * 0.05235987756;
    return Vertex(vec4f(p,0.,1.), p*vec2f(4./3.,1.), vec2f(cos(t),sin(t)));
}
@fragment fn fs(v:Vertex) -> @location(0) vec4f {
    let r = length(v.uv);
    let d = dot(v.uv, v.direction);
    let band = abs(r-0.64);
    let orbit = distance(v.uv, v.direction * 0.64);
    var col = vec3f(0.018,0.044,0.11) + vec3f(0.01,0.1,0.15)*(1.-min(r,1.));
    if (band<0.012 || abs(r-0.78)<0.003) {col=vec3f(0.06,0.6,0.63);}
    if (r<0.42) {col=mix(vec3f(0.0,0.3,0.5),vec3f(0.15,1.,0.8),d+0.5);}
    if (orbit<0.074) {col=vec3f(1.,0.6,0.1);}
    return vec4f(col,1.);
}
