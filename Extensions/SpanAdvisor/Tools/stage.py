"""Materialize a separate CloudSpan project. Never edit the input project in place."""
import argparse
import json
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
SKIP = {'.git', 'Saved', 'Binaries', 'Intermediate', '__pycache__'}


def put(path, data):
    path.parent.mkdir(exist_ok=True, parents=True)
    if not path.is_file() or path.read_bytes() != data:
        path.write_bytes(data)


def replace(text, old, new, expected=1):
    if text.count(old) != expected:
        raise ValueError(f"Wrong base version near {old!r}. Use CloudSpan 1.0.1.")
    return text.replace(old, new)


def patch(path, data):
    if path.suffix.lower() not in {'.uproject', '.cs', '.ps1', '.cpp', '.h'}:
        return data
    name = path.name
    s = data.decode('utf-8-sig').replace('\r\n', '\n')
    if name == 'CloudSpan.uproject':
        project = json.loads(s)
        if any(p['Name'] == 'SpanAdvisor' for p in project['Plugins']):
            raise ValueError('Select the original project as --base.')
        project['Plugins'].append({'Name': 'SpanAdvisor', 'Enabled': True})
        s = json.dumps(project, indent=4, ensure_ascii=False) + '\n'
    elif name == 'CloudSpan.Build.cs':
        s = replace(s, '"SpanStress"', '"SpanStress", "SpanAdvisor"')
    elif name == 'Lab.ps1':
        s = replace(s, '"Build","GameBuild"', '"AdvisorTest","PackAdvisorTest","AdvisorAudit","PackAdvisorAudit","Build","GameBuild"')
        s = replace(s, "'Test','Bench','WalkTest'", "'Test','Bench','WalkTest','AdvisorAudit'")
    elif name == 'SpanMode.cpp':
        s = replace(s, '"CloudSpan_01"', '"CloudSpan_Advisor_01"')
        s = replace(s, '#include "SpanMode.h"', '#include "SpanMode.h"\n#include "RidgeAdvisor.h"')
        s = replace(s, 'if (Run==TEXT("Test") ||', 'if (Run==TEXT("AdvisorAudit") || Run==TEXT("Test") ||')
        s = replace(s, '    ++Frame;', '    ++Frame;\n    if (Frame==4 && Run==TEXT("AdvisorAudit")) Finish(Ridge::RunAdvisorAudit(*this));')


        s = replace(s, '    Latch=CreateDefaultSubobject', '    Advisor=CreateDefaultSubobject<USpanAdvisorComponent>(TEXT("SpanAdvisor"));\n    Latch=CreateDefaultSubobject')
        s = replace(s, '    Select(Level);', '''    const bool Compare=!bCapture && FParse::Param(FCommandLine::Get(),TEXT("SpanCompare"));
    if (Compare) Level=3;
    Select(Level);
    if (Compare && !FParse::Param(FCommandLine::Get(),TEXT("SpanTrail"))) {OpenAdvice(true);LoadComparison();}
    else if (!bCapture && FParse::Param(FCommandLine::Get(),TEXT("SpanAssist")) &&
        !FParse::Param(FCommandLine::Get(),TEXT("SpanTrail"))) OpenAdvice(true);''')
    elif name == 'SpanMode.h':
        s = replace(s, '    UPROPERTY() TObjectPtr<UTwinLatchComponent> Latch;', '''    UPROPERTY() TObjectPtr<class USpanAdvisorComponent> Advisor;
    UPROPERTY() TObjectPtr<UTwinLatchComponent> Latch;''')
    elif name == 'RidgeSession.h':
        s = replace(s, '#include "SpanMode.h"', '#include "SpanMode.h"\n#include "RidgeAdvisor.h"')
        s = replace(s, 'Speed,Trail };', '''Speed,Trail,
    Advice,AdviceOwn,AdviceReference,AdviceCancel,AdviceApply,AdviceFreeze,AdviceClear,AdvicePrev,AdviceNext,
    DemoWood,DemoSteel,Offer0,Offer1,Offer2,Offer3,Bay0,Bay1,Bay2,Bay3,Bay4,Bay5,Bay6,Bay7 };''')
        s = replace(s, '    FTrail Trial;', '''    FTrail Trial;
    FAdviceDesk Desk;
    void OpenAdvice(bool UseReference);
    void CloseAdvice();
    void LoadComparison();
    void FilterAdvice();
    void ApplyAdvice();
    void AdviceInput(P AtPos,double Dt);
    bool AdvisorTest(double Dt);''')
    elif name == 'RidgeLogic.cpp':
        s = replace(s, '    case EButton::Trail:', '    case EButton::Advice: OpenAdvice(false);return;\n    case EButton::Trail:')
        s = replace(s, '    if (H.Run==TEXT("InputTest")) AtPos=ReplayCursor;', '''    if (H.Run==TEXT("InputTest") || H.Run==TEXT("AdvisorTest")) AtPos=ReplayCursor;
    if (Desk.bOpen){AdviceInput(AtPos,Dt);return;}
    if (Press(EKeys::B) && Phase==EFlow::Build && !bHelp && !bQuit && !bHide){OpenAdvice(false);return;}''')
    elif name == 'RidgeHUD.cpp':
        s = replace(s, '    void Key(double I', '#include "RidgeAdvicePanel.inl"\n    void Key(double I')
        s = replace(s, '    FUI A(Canvas,*this);', '    FUI A(Canvas,*this);\n    if (Desk.bOpen){A.AdvicePanel();return;}')
        s = replace(s, '    if (Build) A.Small(EButton::Trail,32,132', '''    if (Build) A.Small(EButton::Advice,206,132,166,TEXT("B   试铺助手"));
    if (Build) A.Small(EButton::Trail,32,132''')
    elif name == 'RidgeCapture.cpp':
        s = replace(s, '    if (H.Run.StartsWith(TEXT("Trail")))', '''    if (H.Run==TEXT("AdvisorTest")){if (AdvisorTest(Dt)) Finish();return;}
    if (H.Run.StartsWith(TEXT("Trail")))''')

    elif name == 'BuildPlugins.ps1':
        s = replace(s, '"SpanStress","SpanWalkway"', '"SpanStress","SpanWalkway","SpanAdvisor"')
        s = replace(s, "'SpanStress','SpanWalkway'", "'SpanStress','SpanWalkway','SpanAdvisor'")
        s = replace(s, '    if ($name -eq "SpanWalkway") {', r'''    if ($name -eq "SpanAdvisor") {
        $options+="-Dependencies=$batch\Input\SpanStress\SpanStress.uplugin"
    }
    if ($name -eq "SpanWalkway") {''')


    else:
        return data
    return s.encode('utf-8')


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--base', type=Path, default=HERE.parents[1])
    p.add_argument('--out', type=Path, required=True)
    args = p.parse_args()
    src = args.base.resolve(strict=True)
    dest = args.out.resolve()
    if src == dest or src in dest.parents or dest in src.parents or dest == HERE or dest in HERE.parents:
        raise ValueError('Use a separate output directory, outside the project.')
    marker = dest / '.span-advisor-build'
    if dest.exists() and any(dest.iterdir()) and not marker.is_file():
        raise ValueError('Use a new directory or a previous SpanAdvisor build directory.')
    if not (src / 'CloudSpan.uproject').is_file():
        raise ValueError('Supply a CloudSpan 1.0.1 folder with --base.')
    files = {}

    def gather(folder, prefix, modify=False):
        for path in sorted(folder.rglob('*')):
            rel = path.relative_to(folder)
            if not path.is_file() or any(part in SKIP for part in rel.parts):
                continue
            key = prefix / rel
            if key in files:
                raise ValueError(f'Overlay collision: {key}')
            files[key] = patch(path, path.read_bytes()) if modify else path.read_bytes()

    for sub in ('Source', 'Content', 'Config', 'Plugins', 'Foley', 'Tools'):
        gather(src / sub, Path(sub), True)
    files[Path('CloudSpan.uproject')] = patch(Path('CloudSpan.uproject'), (src / 'CloudSpan.uproject').read_bytes())
    files[Path('LICENSE')] = (HERE.parents[1] / 'LICENSE').read_bytes()
    gather(HERE / 'Plugins', Path('Plugins'))
    gather(HERE / 'Game', Path('Source/CloudSpan'))
    put(marker, b'CloudSpan Advisor independent build\n')
    for rel, data in files.items():
        dst = dest / rel
        if dest not in dst.resolve().parents:
            raise ValueError(f'Link leaves the output directory: {dst}')
        put(dst, data)
    print(f'{len(files)} files ready in {dest}')


if __name__ == '__main__':
    main()
