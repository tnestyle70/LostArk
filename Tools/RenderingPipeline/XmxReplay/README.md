# XMX 실시간 표시와 두 프레임 리플레이

## 실시간 월드 표시

아래 빌드·등록을 끝낸 뒤 `LOSTARK_GRAPHICS_BACKEND=d3d11on12`로 Client를 실행한다. Debug F1 **Rendering Workbench → Display Preview → Live frame generation (XMX)** 또는 Release F1 **Optimization Benchmark → Live frame generation (XMX)**에서 배수를 선택한다. 처음 켤 때 모델을 준비하는 동안 실제 게임 프레임으로 계속 표시한다. 배수를 1로 돌리면 생성과 추가 Present를 끝낸다. 팀 장면 프로필이나 실행 설정의 기본값은 저장하지 않는다.

`LostArkLiveXmx.dll`은 등록된 SHA-256을 검사한 뒤 선택한 세션에서만 로드된다. 네이티브 D3D12 목록 하나에 현재·이전 월드 입력으로 1~5개의 중간 프레임을 기록한다. 원본 Intel 모델과 addon에서 데이터로 읽은 프로그램, 실제 생성 성공, GPU fence와 Present 성공은 각각 확인한다. LostArk가 추가 Present와 복구를 담당하고 게임 시뮬레이션과 서버 tick은 실프레임 기준이다. NVIDIA Streamline/Reflex 지연 계측은 별도 통합 범위다.

실시간 입력은 HUD 전 RGBA8, UI 포함 RGBA8, R32 NDC 깊이, RG16 현재→이전 픽셀 이동량이다. 현재 화면의 겹침·조명 변화와 투명 효과에서는 영상 기반 움직임 추정에 오차가 생길 수 있다. 월드·시점 전환, 프레임 누락, 배수 변경과 resize에서 이전 입력의 사용을 끊는다. 창 크기 변경·해제 시 실행 중인 명령이 끝난 뒤 SDK context와 shader/model 패치를 복원한다. 실시간 모듈은 D3D11On12의 COM 자원을 빌린 한 번의 명령 기록 동안만 접근한다. `Engine/Public/LiveXmxABI.h`가 해당 입력의 정본이다.

## 오프라인 리플레이

Debug Client의 **F1 → Rendering Workbench → Display Preview → Graphics**에서 두 월드 프레임의 색·깊이·카메라를 저장한다. **Generate intermediate frames**는 등록한 외부 프로세스에서 선택한 두 프레임 사이의 1~5장을 만들고 각 결과를 PNG로 연다. 전투 시뮬레이션, swap chain의 Present, Reflex 마커와 디스플레이 지연은 여기서 측정하지 않는다.

## 외부 호스트 빌드와 등록

Windows x64 Visual Studio C++ 도구, Direct3D 12 사용 가능한 NVIDIA GPU, Python 환경이 필요하다. Python에는 `numpy`, `opencv-python`, `Pillow`를 설치한다. 아래 명령은 저장소 루트에서 실행한다. 경로는 사용자가 준비한 파일과 쓰기 가능한 외부 폴더로 바꾼다.

1. MFG Unlock 1.8.0 소스 ZIP 또는 해제한 소스와 같은 릴리스의 `renodx-mfgunlock.addon64`를 준비한다. 소스 기준 커밋은 `0f7be83945f4ce88132d4e96b74c8995bf9b2614`이다. [MFG Unlock 1.8.0 릴리스](https://github.com/mavismmg/MFGAdaUnlock-RenoDx/releases/tag/1.8.0)
2. `libxess_fg.dll` 1.3.1.78 및 같은 배포본의 `libxell.dll`과 라이선스를 한 폴더에 준비한다. 빌드 스크립트가 두 DLL과 addon의 SHA-256, 15개 upstream 소스, 54개 프로그램·manifest·7개 대체 shader를 검증한다. [Intel XeSS 원본 revision](https://github.com/intel/xess/tree/de0fb9c1c510661c571164e1418ceca8101dab69) · [릴리스의 파일별 경로와 해시](https://github.com/mavismmg/MFGAdaUnlock-RenoDx/blob/0f7be83945f4ce88132d4e96b74c8995bf9b2614/src/addons/mfgunlock/xemfg/dependency_catalog.json)
3. 새 출력 디렉터리를 지정한다. ZIP에 들어 있는 실제 컴파일 입력만 꺼낸다. 추출된 원본을 쓰려면 `-SourceArchive` 대신 `-SourceRoot`를 지정한다.

```powershell
$provider = Join-Path $env:LOCALAPPDATA 'LostArk/Research/XmxProvider-1.8.0'
& ./Tools/RenderingPipeline/XmxReplay/Build-XmxReplay.ps1 `
    -SourceArchive '<MFG Unlock 1.8.0 소스 ZIP>' `
    -Addon '<renodx-mfgunlock.addon64 경로>' `
    -IntelDirectory '<Intel DLL과 라이선스 폴더>' `
    -OutputDirectory $provider
& ./Tools/RenderingPipeline/Register-XmxReplay.ps1 `
    -Generator (Join-Path $provider 'XmxReplayHost.exe')
```

등록은 개인 `%LOCALAPPDATA%/LostArk/Graphics/XmxReplay/settings.ini`에 interpreter·runner·generator 경로와 실시간 bridge 경로·SHA-256을 저장한다. 새 빌드 디렉터리에는 `XmxReplayHost.exe`, `LostArkLiveXmx.dll`, `provider.json`이 함께 생성된다. 베른 벽 샘플과 같은 사전 계산 쌍을 함께 사용할 때는 `-ModelSample '<프레임 쌍 폴더>'`를 추가한다. 새 PC에서는 월드 **Capture frame pair → Last world capture**만으로 시작할 수 있다. 저장소나 Python 설치를 옮겼다면 등록 명령을 다시 실행한다. 앱의 이전 결과는 생성 실패 뒤에도 열어 볼 수 있다.

## 입력과 결과

- 월드 캡처는 EXE 기준 `../BenchmarkCaptures/temporal_*/`에 `0-color.dds`·`1-color.dds`(HUD 전 RGBA8), `0-depth.dds`·`1-depth.dds`(RGBA32F, R에 D3D NDC 깊이), `0.json`·`1.json`(연속 draw ID, 레벨, 크기, row-major view/projection)을 쓴다.
- 월드 변환기는 현재 픽셀에서 이전 픽셀로의 이동량을 렌더 픽셀 단위로 추정한다. 왕복 오차 1px 이하의 질감 있는 영역은 영상의 optical flow, 그 밖에서는 이전 깊이가 맞는 static-world camera reprojection, 남은 영역은 0을 사용한다. 움직이는 투명 효과/스키닝 모델의 실제 이전 정점 정보는 이 캡처에 없다.
- 외부 호스트의 명령은 `XmxReplayHost.exe <배수 2..6> <프레임 쌍 폴더>`다. 폴더의 ASCII `dimensions.txt`는 공백으로 구분한 너비·높이이며, `0`과 `1` 각각에 `.rgba`(RGBA8), `.r32`(NDC depth), `.rg16`(RG16_FLOAT motion), `.projection`(16개 float32 row-major)이 필요하다. little-endian, 상단 행부터 연속 저장한다. 첫 프레임은 history reset, 카메라 jitter는 0이다.
- 호스트는 자체 D3D12 장치와 GPU fence를 쓰고 addon을 데이터 리소스로만 연다. upstream 생성기가 interpolation 성공을 반환한 모든 프레임을 readback한다. Python 실행기는 provider의 SHA 및 실프레임 2장·중간 결과 전부의 크기와 SHA를 확인한다. 동일 픽셀 때문에 보간을 구별할 수 없는 정지 쌍은 실패로 기록한다.
- 성공한 실행 폴더 `xmx_*/`에는 GPU RGBA, 각 PNG, `generator.log`, `replay.json`이 있다. `xmx_*.failed/failure.txt`에는 실패 사유가 남는다. 생성 시간은 실제 게임 FPS·입력 지연과 독립이다.
