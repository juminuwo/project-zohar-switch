use naga::{back::spv, front::wgsl, valid, ShaderStage};
fn main() {
    let source = std::fs::read_to_string("card.wgsl").unwrap();
    let module = wgsl::parse_str(&source).unwrap_or_else(|e| panic!("{}", e.emit_to_string(&source)));
    let info = valid::Validator::new(valid::ValidationFlags::all(), valid::Capabilities::empty())
        .validate(&module).unwrap();
    for (entry, stage) in [("vs", ShaderStage::Vertex), ("fs", ShaderStage::Fragment)] {
        let pipe = spv::PipelineOptions {shader_stage:stage, entry_point:entry.into()};
        let words = spv::write_vec(&module,&info,&spv::Options::default(),Some(&pipe)).unwrap();
        let bytes: Vec<_> = words.iter().flat_map(|w| w.to_le_bytes()).collect();
        std::fs::write(format!("out/{entry}.spv"),bytes).unwrap();
        let values = words.iter().map(|x| x.to_string()).collect::<Vec<_>>().join(",");
        std::fs::write(format!("out/{entry}.h"),format!("static const uint32_t {entry}_code[]={{ {values} }};\n")).unwrap();
    }
}
