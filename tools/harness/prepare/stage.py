"""Run the official Windows build CLI on an isolated, routed A/B project."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess

REPO = Path(__file__).resolve().parents[3]
BUILDS = REPO.parent/'builds'
PAIR = BUILDS/'helengine-ps2/ps2/harness/pair'
SCENES = 'DemoDiscMainMenu;harness-code'
SETTINGS = 'settings/platform.ps2.json'


def lease():
    """Confine all intermediate CLI inputs and outputs to this agent's verified lease."""
    root = Path(os.environ['HELWORKS_SWEET_TEMP'])
    if root.parent != Path('C:/sweet-temp') or root.resolve(strict=True) != root:
        raise ValueError('expected verified Sweet Storage lease')
    return root


def run(root, variant, separate_managed):
    """Build a routed Demo Disc variant using the official PS2 builder and ISO packager."""
    base = lease()
    if root.resolve(strict=True).parent != base:
        raise ValueError('expected a project inside the private lease')
    prepared = json.loads((root/'prepared.json').read_bytes())
    if prepared['scenes'] != SCENES:
        raise ValueError('unexpected scene pair')
    work = root/variant
    project = work/'game/project.heproj'
    version = json.loads(project.read_bytes())['requiredEngineVersion']
    registry = work/'registry'
    registry.mkdir(exist_ok=True)
    builder = base/'managed/bin/helengine.ps2.builder/debug/helengine.ps2.builder.dll'
    setting = dict(engineVersion=version, platformId='ps2', displayName='Sony PlayStation 2',
                   builderAssemblyPath=str(builder.resolve(strict=True)), playerSourceRootPath=str(REPO),
                   generatedCoreCppRootPath='', pluginManifestPath=(
                       '' if separate_managed else str((REPO/'platform-plugin.json').resolve(strict=True))))
    (registry/'platforms.json').write_text(json.dumps(dict(platforms=[setting])), encoding='utf8')
    cli = work/'cli'
    if not cli.exists():
        shutil.copytree(BUILDS/'helengine-ps1/ps1/cd/managed/bin/helengine.buildcli/debug', cli,
                        ignore=shutil.ignore_patterns('codegen'))
        shutil.copytree(BUILDS/'helengine-ps1/code-loop/managed/bin/helengine.buildcli/debug/codegen', cli/'codegen')
    env = dict(os.environ, TEMP=str(base), TMP=str(base), TMPDIR=str(base), DOTNET_CLI_HOME=str(base),
               HELENGINE_ENGINE_USER_SETTINGS_ROOT=str(registry),
               HELENGINE_SOURCE_ROOT=str(REPO.parent/'helengine'), HELENGINE_PS2_REPOSITORY_ROOT=str(REPO),
               HELENGINE_BUILD_WORKSPACE_ROOT=str(work/'workspace'),
               HELENGINE_BUILD_CACHE_ROOT=str(work/'cache'), HELENGINE_BUILD_CONFIGURATION='Debug',
               HELENGINE_BUILD_PROFILE='debug', MSBUILDDISABLENODEREUSE='1', DOTNET_CLI_USE_MSBUILD_SERVER='0',
               DOTNET_CLI_TELEMETRY_OPTOUT='1', DOTNET_PROCESSOR_COUNT='4', UseArtifactsOutput='true',
               UseSharedCompilation='false', ArtifactsPath=str(work/'artifacts'), NuGetAudit='false',
               RestoreSources=str(Path.home()/'.nuget/packages'), NUGET_PACKAGES=str(Path.home()/'.nuget/packages'),
               PYTHONDONTWRITEBYTECODE='1')
    command = ['dotnet', cli/'helengine.buildcli.dll', '--default-font-source', 'C:/Windows/Fonts/arial.ttf',
               '--project', project, '--scenes='+SCENES, '--build', 'ps2', '--build-profile', 'debug',
               '--output', work/'output']
    log = work/'build.log'
    with log.open('wb') as stream:
        result = subprocess.run(command, env=env, cwd=REPO, stdout=stream, stderr=subprocess.STDOUT)
    if result.returncode:
        tail = log.read_text(errors='replace')[-2200:]
        raise RuntimeError(tail)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path)
    parser.add_argument('variant', choices=['A','B'])
    parser.add_argument('--separate-managed', action='store_true',
                        help='emit only base CLI inputs and use managed.py for the PS2 platform units')
    args = parser.parse_args()
    run(args.root, args.variant, args.separate_managed)
