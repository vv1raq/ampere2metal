//! Minimal AIR/LLVM-IR -> SPIR-V 1.3 translator for the `accel` feature.
//!
//! This is not a complete Metal AIR frontend: only one AIR stage metadata
//! declaration and a strict subset of textual LLVM IR are accepted, with no
//! stage I/O or descriptor-metadata lowering. Unsupported input is rejected
//! instead of skipped. See `docs/DRIVER.md#air-to-spir-v-shader-translator`.
//! Pure Rust parsing/emission; calls `llvm-dis`/`spirv-val` externally.
//!
//! With the `accel` feature, also provides:
//! - Direct MSL -> SPIR-V 1.3 compiler (`msl` module)
//! - GA106 (NVIDIA Ampere SM86) ISA backend (`ga106_isa` module)
//! - GFX11 (AMD RDNA3) ISA backend (`gfx11_isa` module)

pub mod air;
pub mod emit;
pub mod ga106_isa;
pub mod gfx11_isa;
pub mod ir;
pub mod llvm;
pub mod msl;
pub mod validate;

use std::path::Path;

#[derive(Debug)]
pub enum ShaderError {
    Parse(String),
    Emit(String),
    Validate(String),
    Tool(String),
}

/// Compile a Metal AIR input (textual LLVM IR or LLVM bitcode) to a SPIR-V 1.3
/// module. `stage` is one of "vertex", "fragment", "kernel", "object"/"task",
/// "mesh", "tile", or a ray-tracing stage ("raygeneration"/"rgen",
/// "intersection"/"rint", "anyhit"/"rahit", "closesthit"/"rchit", "miss"/"rmiss",
/// "callable"/"rcall") and must match the single `!air.<stage>` metadata
/// declaration. The LLVM IR must be inside the strict subset described in
/// `docs/DRIVER.md`; the emitted module is checked with `spirv-val` before it
/// is returned.
pub fn compile(air_ir: &[u8], stage: &str, scratch: &Path)
    -> Result<Vec<u8>, ShaderError>
{
    let textual = llvm::to_textual(air_ir, scratch)
        .map_err(ShaderError::Tool)?;
    let parsed = air::parse(&textual, stage)
        .map_err(ShaderError::Parse)?;
    let spirv = emit::emit(&parsed)
        .map_err(ShaderError::Emit)?;
    validate::run(&spirv)
        .map_err(ShaderError::Validate)?;
    Ok(spirv)
}

/// Compile MSL source directly to SPIR-V 1.3 (feature-gated).
/// Returns a list of compiled entry points with their SPIR-V binaries.
#[cfg(feature = "accel")]
pub fn compile_msl_to_spirv(source: &str) -> Result<Vec<msl::CompiledMsl>, ShaderError> {
    msl::compile_source(source).map_err(ShaderError::Parse)
}

/// Compile MSL source directly to GA106 (NVIDIA Ampere SM86) ISA.
/// Returns a list of compiled entry points with their GA106 binaries.
#[cfg(feature = "accel")]
pub fn compile_msl_to_ga106(source: &str, stage: &str, entry: Option<&str>)
    -> Result<ga106_isa::Ga106ShaderBinary, ShaderError>
{
    ga106_isa::compile_msl(source, stage, entry).map_err(ShaderError::Emit)
}

/// Compile MSL source directly to GFX11 (AMD RDNA3) ISA.
#[cfg(feature = "accel")]
pub fn compile_msl_to_gfx11(source: &str, stage: &str, entry: Option<&str>)
    -> Result<gfx11_isa::Gfx11ShaderBinary, ShaderError>
{
    gfx11_isa::compile_msl(source, stage, entry).map_err(ShaderError::Emit)
}

/// Compile LLVM IR / AIR text to GA106 ISA.
pub fn compile_ir_to_ga106(source: &str, stage: &str, entry: Option<&str>)
    -> Result<ga106_isa::Ga106ShaderBinary, ShaderError>
{
    ga106_isa::compile_ir(source, stage, entry).map_err(ShaderError::Emit)
}

/// Compile LLVM IR / AIR text to GFX11 ISA.
pub fn compile_ir_to_gfx11(source: &str, stage: &str, entry: Option<&str>)
    -> Result<gfx11_isa::Gfx11ShaderBinary, ShaderError>
{
    gfx11_isa::compile_ir(source, stage, entry).map_err(ShaderError::Emit)
}

/// Auto-detect input format (MSL / LLVM IR / AIR text) and compile to GA106 ISA.
pub fn compile_auto_to_ga106(source: &str, stage: &str, entry: Option<&str>)
    -> Result<ga106_isa::Ga106ShaderBinary, ShaderError>
{
    ga106_isa::compile_auto(source, stage, entry).map_err(ShaderError::Emit)
}
