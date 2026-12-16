"""Run the CLI's additional PS2 managed-project conversion into its own fixed output slot."""
import argparse
import json
import os
from pathlib import Path
import subprocess

from gameplay import TOOL, CATALOG
from retain import PAIR, REPO, lease, retain, sha, tree, require


def run():
    """Generate the native PS2 assets and serializers using the same converter as both routed builds."""
    base = lease()
    plugin = REPO/'platform-plugin.json'
    relative, = json.loads(plugin.read_bytes())['generatedCoreProjectPaths']
    project = REPO/relative
    require(project.resolve() == REPO/'managed/helengine.ps2/helengine.ps2.csproj', 'wrong project')
    generated = base/'managed-conversion'
    env = dict(os.environ, TMP=str(base), TEMP=str(base), TMPDIR=str(base), DOTNET_CLI_HOME=str(base),
               NUGET_PACKAGES=str(Path.home()/'.nuget/packages'), NuGetAudit='false',
               RestoreSources=str(Path.home()/'.nuget/packages'), DOTNET_PROCESSOR_COUNT='4',
               DOTNET_CLI_TELEMETRY_OPTOUT='1', MSBUILDDISABLENODEREUSE='1', DOTNET_CLI_USE_MSBUILD_SERVER='0',
               UseSharedCompilation='false', UseArtifactsOutput='true', ArtifactsPath=str(base/'ps2-artifacts'))
    options = (PAIR/'profile/options.txt').read_text().splitlines()
    command = [TOOL,'--cpp','--project',project,'--output',generated,'--feature-catalog',CATALOG,
               '--platform','ps2','--language','cpp','--endianness','little']
    for option in options:
        if not option.startswith('runtime-specialization='):
            command.extend(['--set',option])
    with (base/'managed-conversion.log').open('wb') as log:
        subprocess.run(['dotnet','restore',project,'-v:q'],env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
        subprocess.run(command,env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
    publish()


def publish():
    """Bind project sources to generated units and identify additional engine dependencies."""
    generated = lease()/'managed-conversion'
    plugin = REPO/'platform-plugin.json'
    relative, = json.loads(plugin.read_bytes())['generatedCoreProjectPaths']
    project = REPO/relative
    options = (PAIR/'profile/options.txt').read_text().splitlines()
    sources = {p.relative_to(project.parent).as_posix():sha(p)
               for folder in ('Assets','Serialization','Plugin')
               for p in (project.parent/folder).rglob('*.cs')}
    owned = {Path(name).stem for name in sources}
    require(not json.loads((generated/'cpp-conversion-report.json').read_bytes())['hasErrors'],'conversion failed')
    target = PAIR/'managed-ps2'
    units, shared = {}, {}
    for name in tree(generated):
        if not name.startswith('Ps2') or not name.endswith(('.cpp','.hpp')):
            continue
        retain(generated/name,target/name)
        if Path(name).stem in owned:
            units[name] = sha(target/name)
        else:
            shared[name] = sha(target/name)
            require(all(sha(PAIR/v/'generated-core'/name)==shared[name] for v in 'AB'),
                    'managed dependency differs from core '+name)
    require(set(units)=={stem+ext for stem in owned for ext in ('.hpp','.cpp')},
            'incomplete managed platform conversion')
    for name in ['Ps2AssetSerializer','Ps2MaterialAsset','Ps2ModelAsset','Ps2TextureAsset']:
        require(name+'.hpp' in units, 'missing '+name)
    receipt = dict(project=sha(project), plugin=sha(plugin), options=options[1:], units=units, sources=sources,
                   sharedCore=shared, converter=sha(TOOL.parent/'cs2.cpp.dll'))
    (PAIR/'managed.json').write_text(json.dumps(receipt,sort_keys=True,indent=2)+'\n',encoding='utf8')
    print(len(units),'PS2 native files')


def check():
    """Recheck platform sources and emitted units without the original conversion workspace."""
    receipt = json.loads((PAIR/'managed.json').read_bytes())
    plugin = REPO/'platform-plugin.json'
    relative, = json.loads(plugin.read_bytes())['generatedCoreProjectPaths']
    project = REPO/relative
    require(sha(project)==receipt['project'] and sha(plugin)==receipt['plugin'], 'PS2 project changed')
    require(sha(TOOL.parent/'cs2.cpp.dll')==receipt['converter'], 'converter changed')
    require((PAIR/'profile/options.txt').read_text().splitlines()[1:]==receipt['options'], 'options changed')
    for name,digest in receipt['sources'].items():
        require(sha(project.parent/name)==digest, 'source changed '+name)
    require(tree(PAIR/'managed-ps2')==receipt['units'] | receipt['sharedCore'], 'managed units changed')
    for name,digest in receipt['sharedCore'].items():
        require(all(sha(PAIR/v/'generated-core'/name)==digest for v in 'AB'), 'core dependency changed')
    print(len(receipt['units']), 'verified PS2 files')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    if not parser.parse_args().check:
        run()
    check()
