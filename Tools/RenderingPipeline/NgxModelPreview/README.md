# 선택 정적 메시의 DLAA와 DLSS Quality

Debug Client의 **F1 → World Scene Tool → Object Details**에서 정적 LOD0 삼각형을 가진 메시를 선택한 뒤 **Evaluate DLAA (static mesh)** 또는 **Evaluate DLSS Quality (static mesh)**를 누른다. 동일 adapter의 전용 D3D11 장치가 메시를 고정 카메라로 렌더하고 평가한 256×256 결과를 창에 올린다. 이 버튼의 배율과 샘플 수는 선택한 모델 미리보기에 해당한다.

같은 카메라와 정지 기하에서 투영에만 Halton jitter를 적용한다. 각 샘플의 실제 color·NDC depth와 jitter를 NGX에 전달한다. 이 장면에서 jitter를 제외한 전경·배경 움직임 벡터는 0이다. 새 요청마다 feature와 history를 새로 만들고 첫 샘플에서 reset한다. DLSS Quality의 입력 크기는 NGX가 질의한 값이다.

## 개인 설치

NVIDIA의 공식 Windows x64 DLSS SDK를 저장소 밖에 준비한다. 검증에 사용한 revision은 `9981c6350dc58c0ce21f024fd65e31e851c31689`이다. Git LFS를 사용하는 체크아웃이면 라이브러리/DLL 본문도 받아야 한다. [NVIDIA DLSS SDK 소스](https://github.com/NVIDIA/DLSS/tree/9981c6350dc58c0ce21f024fd65e31e851c31689)

```powershell
& ./Tools/RenderingPipeline/NgxModelPreview/Install-NgxModelPreview.ps1 -SdkRoot '<외부 NVIDIA DLSS SDK 폴더>'
```

스크립트는 `lib/Windows_x86_64/rel/nvngx_dlss.dll`의 NVIDIA 서명을 확인한 뒤 자체 bridge만 `%LOCALAPPDATA%/LostArk/Graphics/NgxPreview`에 빌드·설치한다. `settings.ini`에는 외부 NVIDIA feature 폴더를 기록하므로 SDK를 이동했으면 설치 명령을 다시 실행한다. 미준비 PC에서 버튼을 누르면 Object Details가 오류를 표시하며 기존 장면과 직전 결과를 유지한다.
