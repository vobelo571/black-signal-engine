"""Prepare private local fixtures without publishing third-party shader sources.

Requires the caller's licensed, effective shader tree. Does not launch a game,
GPU test, compiler, or modify that tree. Output must be a NEW directory outside
this source repository; keep it private and do not commit generated headers.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--shader-root', type=Path, required=True,
                   help='Effective shaders directory containing r3/')
    p.add_argument('--output', type=Path, required=True,
                   help='New private fixture/build directory outside the repository')
    args = p.parse_args()
    source = Path(__file__).resolve().parent
    root = source.parents[2]
    renderer = root / 'src/Layers/xrRenderPC_R4'
    output = args.output.resolve()
    if output == root or root in output.parents:
        p.error('Output must be outside the source repository (generated files contain external assets).')
    if output.exists():
        p.error('Output must not exist; no existing files will be overwritten.')
    entries = re.findall(r'\{"([^"]+)", "([0-9a-f]{64})"\}',
                         (renderer / 'black_signal_ao_contract.h').read_text(encoding='utf-8-sig'))
    if len(entries) != 50:
        p.error('Unexpected contract length; review the fixture generator against the new contract.')
    rows = []
    for relative, expected in entries:
        physical = (args.shader_root / relative).resolve()
        if not physical.is_file():
            p.error('Missing effective shader: ' + relative)
        if hashlib.sha256(physical.read_bytes()).hexdigest() != expected:
            p.error('Effective shader differs from pinned contract: ' + relative)
        rows.append((relative.replace('/', '\\'), str(physical)))
    # Emit only after validating every input, and only to a new private directory.
    output.mkdir(parents=True, exist_ok=False)
    shader = (args.shader_root / 'r3/ssfx_ao_blur.ps').read_text(encoding='utf-8-sig')
    shader = '\n'.join(line for line in shader.splitlines() if not line.startswith('#include'))
    declarations = ('Texture2D s_position; SamplerState smp_nofilter; '
                    'SamplerState smp_rtlinear; SamplerState smp_linear; '
                    'struct p_screen {float4 hpos:SV_Position;float2 tc0:TEXCOORD0;};\n')
    (output / 'reference_ps.h').write_text(
        'static const char reference_ps[] = R"BSAO(' + declarations + shader + ')BSAO";\n', encoding='utf-8')
    (output / 'contract_test_sources.h').write_text(
        'static const struct {const char* path;const char* physical;} test_sources[] = {\n'
        + ''.join('{' + json.dumps(a) + ',' + json.dumps(b) + '},\n' for a, b in rows)
        + '};\n', encoding='utf-8')
    for name in ('test_gpu.cpp', 'test_contract.cpp', 'compile_probe.cpp'):
        text = (source / name).read_text(encoding='utf-8-sig')
        text = text.replace('../../../src/Layers/xrRenderPC_R4/', '')
        (output / name).write_text(text, encoding='utf-8')
    print('Private fixtures prepared. External shader sources and absolute paths must not be published.')
    print('In an x64 MSVC developer shell, use /I pointing to: ' + str(renderer))
    print('Compile test_gpu.cpp and test_contract.cpp with /std:c++17 /EHsc /O2 /W4 /WX /DNOMINMAX.')
    print('compile_probe.cpp is compile-only (/c). Run GPU tests only when no game/benchmark is running.')


if __name__ == '__main__':
    main()
