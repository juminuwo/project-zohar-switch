const fs=require("fs"), root=process.cwd(), db=require(root+"/build/dev/compile_commands.json");
let build='builddir = build/nx\nrule compile\n  command = $cc $flags -MMD -MF $out.d -c $in -o $out\n  depfile = $out.d\n  deps = gcc\n  description = $in\n';
const files=[];
for(const row of db){
 const unit=row.output.match(/CMakeFiles\/(.*?)\.dir/)[1];
 if(!/^(zohar(_(toml|imgui|xxhash|chdr|base|engine_.*|x[123]_(saves|convert)|x2_.*|lang|app_convert))?|chdr-lzma|miniz|rmlui_core)$/.test(unit))continue;
 const src=row.file.replace(root+'/','');
 const out='build/nx/obj/'+unit+'/'+src+'.o';
 const cpp=src.endsWith('.cpp');
 const cc=cpp?'aarch64-none-elf-g++ -mtp=soft':'clang --target=aarch64-none-elf -isystem /opt/devkitpro/devkitA64/aarch64-none-elf/include';
 let opts=row.command.split(' -o ')[0].split(' ').slice(1).filter(x=>!/^(-W|-O|-pedantic|-fPIC|-fPIE|-fmacro-prefix-map)/.test(x)).join(' ').replaceAll(require("path").resolve(process.env.SWITCH_PROBE_ROOT,"out/linux/include"),"/probe/out/linux/include").replaceAll(root+"/","");
 opts=opts.replaceAll('-isystem /usr/include/freetype2','').replaceAll('-isystem /usr/include','');
 if (!cpp && opts.includes('-ftrivial-auto-var-init=zero')) opts+=' -enable-trivial-auto-var-init-zero-knowing-it-will-be-removed-from-clang';
 if (unit==="zohar_imgui") opts+=" -DIMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS";
 const flags='-march=armv8-a+crc+crypto -mtune=cortex-a57 -fPIE -O1 -D__SWITCH__ -D_GNU_SOURCE -Ibuild/nx/prefix/include -I/opt/devkitpro/libnx/include -I/opt/devkitpro/portlibs/switch/include -I/opt/devkitpro/portlibs/switch/include/freetype2 '+(cpp?'':'-Wno-everything ')+opts;
 build+='build '+out+': compile '+src+'\n  cc = '+cc+'\n  flags = '+flags+'\n';
 files.push(out);
}
fs.writeFileSync('build/nx/compile.ninja',build);
fs.writeFileSync('build/nx/objects.rsp',files.join('\n')+'\n');
