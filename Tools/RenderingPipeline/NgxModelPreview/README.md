# 선택 정적 메시의 DLAA와 DLSS Quality

Debug Client의 **F1 → World Scene Tool → Object Details**에서 정적 LOD0 삼각형을 가진 메시를 선택한 뒤 **Evaluate DLAA (static mesh)** 또는 **Evaluate DLSS Quality (static mesh)**를 누른다. 동일 adapter의 전용 D3D11 장치가 메시를 고정 카메라로 렌더하고 평가한 256×256 결과를 창에 올린다. 이 버튼의 배율과 샘플 수는 선택한 모델 미리보기에 해당한다.

같은 카메라와 정지 기하에서 투영에만 Halton jitter를 적용한다. 각 샘플의 실제 color·NDC depth와 jitter를 NGX에 전달한다. 이 장면에서 jitter를 제외한 전경·배경 움직임 벡터는 0이다. 새 요청마다 feature와 history를 새로 만들고 첫 샘플에서 reset한다. DLSS Quality의 입력 크기는 NGX가 질의한 값이다.

## 개인 설치

NVIDIA의 공식 Windows x64 DLSS SDK를 저장소 밖에 준비한다. 검증에 사용한 revision은 `9981c6350dc58c0ce21f024fd65e31e851c31689`이다. Git LFS를 사용하는 체크아웃이면 라이브러리/DLL 본문도 받아야 한다. [NVIDIA DLSS SDK 소스](https://github.com/NVIDIA/DLSS/tree/9981c6350dc58c0ce21f024fd65e31e851c31689)

```powershell
& ./Tools/RenderingPipeline/NgxModelPreview/Install-NgxModelPreview.ps1 -SdkRoot '<외부 NVIDIA DLSS SDK 폴더>'
```

스크립트는 `lib/Windows_x86_64/rel/nvngx_dlss.dll`의 NVIDIA 서명을 확인한 뒤 자체 bridge만 `%LOCALAPPDATA%/LostArk/Graphics/NgxPreview`에 빌드·설치한다. `settings.ini`에는 외부 NVIDIA feature 폴더를 기록하므로 SDK를 이동했으면 설치 명령을 다시 실행한다. 미준비 PC에서 버튼을 누르면 Object Details가 오류를 표시하며 기존 장면과 직전 결과를 유지한다.
## 저장된 두 월드 프레임 평가

Debug F1 **Rendering Workbench → Display Preview → Graphics → Capture frame pair**로 저장한 `temporal_*` 디렉터리를 입력한다. 원래 창이나 Client를 다시 실행하지 않고 별도 D3D12 장치에서 공식 NGX `EvaluateFeature`를 호출한다. 이 경로는 D3D11On12에서 `ID3D11Device`로 NGX 지원을 질의하는 경로와 독립이다.

```powershell
$provider = Join-Path $env:LOCALAPPDATA 'LostArk/Research/NgxCaptureReplay'
& ./Tools/RenderingPipeline/NgxModelPreview/Build-NgxCaptureReplay.ps1 `
    -SdkRoot '<외부 NVIDIA DLSS SDK 폴더>' -OutputDirectory $provider
python ./Tools/RenderingPipeline/replay_ngx_pair.py '<temporal_* 캡처 폴더>' `
    --provider (Join-Path $provider 'NgxCaptureReplay.exe') --mode quality --output '<새 결과 폴더>'
```

- Python 3.11 이상과 NumPy, OpenCV, Pillow를 사용한다. 빌드는 새 외부 폴더에 실행 파일과 `provider.json`을 만든다. NVIDIA feature DLL의 서명과 해시를 확인하고 외부 SDK 경로로 로드한다.
- `--mode dlaa`는 캡처 크기 그대로, `--mode quality`는 캡처 해상도를 실제 입력으로 두고 가로·세로 약 1.5배로 재구성한다. NGX의 권장 해상도 및 허용 범위를 질의한다. 한 캡처에서 두 모드를 비교하려면 서로 다른 결과 폴더를 지정한다.
- 두 입력의 색은 HUD 이전에 이미 톤 매핑된 SDR이다. 캡처의 jitter는 (0, 0)으로 유지한다. 실제 깊이·카메라로 정적 재투영을 계산하고 움직이는 이미지 영역의 픽셀 이동량은 양방향 optical flow로 추정한다. 첫 프레임과 카메라가 크게 바뀐 두 번째 프레임에서 NGX history를 reset한다. 과거 bone transform이나 캡처 당시의 실제 프레임 간격은 이 파일에 없다.
- 각 프레임의 입력 PNG, 재구성 PNG, RGBA16F 출력(RGB readback·alpha 1), `ngx.log`, `replay.json`을 확인할 수 있다. 두 번째 결과는 같은 feature의 이전 평가 이력을 사용할 수 있다. 실패는 `.failed/failure.txt`에 기록한다. 이 비교로 확인하는 범위는 저장된 픽셀의 평가와 재구성이며, 플레이 중 내부 렌더 해상도·FPS는 바뀌지 않는다.
