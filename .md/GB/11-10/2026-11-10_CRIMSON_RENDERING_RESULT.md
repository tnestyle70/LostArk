# 붉은사막 렌더링 조사와 LostArk 미리보기

## G00 공개 모드와 배포본 조사

MFG Unlock 1.8.0은 게임의 DLSS-G evaluate 경계에서 프레임 입력과 출력을 가로채 Intel 생성 모델에 전달한다. RenoDX의 게임별 셰이더 교체와 범용 DLSS-NR의 구조·톤 조정은 각각 다른 입력을 사용한다. 드라이버의 DLSS 모델 override 역시 별도 계층이다. 이 구분에 따라 ImGui 조작에서 실제로 실행할 수 있는 합성, 정적 메시 평가, 두 프레임 리플레이를 연결했다. [MFG 1.8.0](https://github.com/mavismmg/MFGAdaUnlock-RenoDx/releases/tag/1.8.0) · [Crimson Desert RenoDX](https://github.com/clshortfuse/renodx/discussions/535) · [NVIDIA DLSS-G](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS_G.md)

설치본의 배치·메시·게임플레이·UI와 PE·DXIL 분석 결과, 원본·SDK·외부 모드 바이너리 및 프레임 증거는 별도 로컬 연구 폴더에 보존했다. 기능 PR은 이 자료를 재배포하지 않는다.

이 PC의 Steam 빌드 26480954에서 설치 파일 289개의 SHA-256을 원본과 대조한 뒤 물리 설치를 D로 옮겼다. 34개 그룹의 PAZ 200개에서 1,781,825개 가상 파일(170,828,545,034바이트)을 복원했다. 검증한 ZIP의 모든 멤버 경로·길이가 패키지 인덱스와 일치했다. 별도 배치 분석기가 읽은 LEVELINFO·PALEVEL 42,871개의 CRC와 후속 메시 판독 111개의 SHA-256도 최종 ZIP과 대조했다. [설치 이동](../../../CrimsonDesert/build-26480954/move-verification/move-result.json) · [패키지 전수 대조](../../../CrimsonDesert/build-26480954/archive-coverage.json) · [배치 CRC](../../../CrimsonDesert/build-26480954/geometry-placement/corpus/zip-member-crc-final.json) · [메시 후속 검증](../../../CrimsonDesert/build-26480954/mesh-inventory/follow-up/final-zip-verification.json)

## G01 장치와 표시 옵션

기본 D3D11과 선택형 D3D11On12가 같은 `CGraphic_Device` 장치 선택·Present·resize 계약을 사용한다. Debug F1 Rendering Workbench의 Display Preview는 세션 프로필 다섯 개를 가지고, 현재 월드의 최종 합성에 EV·블룸 기여·명암·채도·샤프닝·색수차·비네트·그레인을 전달한다. HDR 자동 노출은 SceneHDR의 로그 휘도 1,024개 표본을 GPU에서 측정하고, 두 개의 1×1 FP32 리소스에 적응 이력을 보관한다. 노출 범위와 밝아짐·어두워짐 시간은 실제 측광에 쓰인다. 저작 프로필의 Save/Publish에는 이 옵션이 들어가지 않는다.

RTX 4070의 독립 장치 검사에서 두 backend 각각 12회 clear 색상 readback 및 Present, 64×64에서 96×128 resize를 확인했다. GPU 측광에서 선형 휘도 0.045/0.72의 동일 면적 조합은 0 EV였다. 어두운 장면에서 0.8초 뒤 +1.264241 EV, 밝은 장면에서 0.3초 뒤 −0.799153 EV를 확인했다. 최종 셰이더 WARP 수치 검사 52건을 통과했다. 자동 노출 +1 EV는 수동 2배와 1e−6 이내에서 일치했다. 옵션 OFF의 기준 픽셀 일치와 초상화 분리도 확인했다.

## G02 모델 한 개에서 실제 GPU 경로 확인

World Scene Tool과 World Level Tool의 Object Details가 선택한 `CModel::Try_GetStaticOcclusionMesh`에서 정적 LOD0 정점·인덱스를 얻는다. DXR 1.1 경로는 BLAS/TLAS를 생성하고 SM6.5의 inline ray query로 1차 가시성과 표면 자체 그림자를 계산한다. NGX 미리보기는 같은 선택 기하에 지터를 적용하고 고정 카메라의 색·깊이·모션 입력으로 DLAA 또는 DLSS Quality를 평가한다. 비동기 결과는 선택과 세대가 일치할 때만 현재 ImGui에 표시한다.

베른 성벽 mesh 0의 정점 1,946개, 삼각형 1,348개를 사용했다. 256² 중 4,756픽셀에서 DXR 1차 광선이 적중했고, 동일 경로에서 자체 그림자를 켜면 335픽셀이 어두워졌다. DLAA는 256→256에서 8회, DLSS Quality는 171→256에서 18회 평가한 뒤 실제 GPU 출력 픽셀을 읽었다. 정적 모델의 출력을 월드 전체 DLSS·Ray Reconstruction으로 해석할 수는 없다.

## G03 월드 캡처와 XMX 리플레이

Graphics 탭에서 요청한 두 연속 월드 draw의 표시 색, packed 깊이, 카메라 행렬, frame ID와 level을 임시 폴더에 기록하고 연속성·범위 검사를 마치면 공개한다. 외부 분석기는 깊이와 카메라로 배경의 재투영을 구하고 색상 영상에서 객체 이동을 추정한다. 재투영의 방향과 픽셀 단위를 확인했으며, 실제 이전 스킨 정점과 투명 이펙트의 motion vector는 이 캡처에 없다.

XMX provider는 upstream 1.8.0 생성기와 검증된 model·shader 리소스, Intel XeFG 1.3.1.78·XeLL 1.3.2.10을 사용한다. 제품 EXE에서 사용자가 명시적으로 등록한 외부 프로세스를 실행하고, 캡처 또는 모델 표본의 프레임 사이에 출력된 PNG를 비교한다. 일반 월드의 swap chain, Reflex, HUD 재합성과 게임플레이 tick은 리플레이를 사용하지 않는다. 설치와 입력 형식은 [XMX 리플레이 안내](../../../Tools/RenderingPipeline/XmxReplay/README.md)에서 설명한다.

RTX 4070에서 성벽 모델의 GPU 이미지를 20px 이동시킨 합성 입력쌍을 평가했다. 6배 설정의 5개 생성 위치는 3.04, 6.77, 10.06, 13.39, 16.54px였고 양 끝 원본과 생성 결과의 SHA-256이 모두 달랐다. WARP 캡처로 만든 두 DDS의 4배 리플레이와 등록된 provider를 C++ `Start_XmxReplay`에서 실행한 3배 모델 표본도 확인했다. 이 수치는 보간 결과의 픽셀 위치다. 지속 게임 FPS와 입력 지연은 측정하지 않았다.

## G04 실제 월드 프레임 생성과 표시

`CMainApp::Render`가 플레이 월드에만 라이브 입력을 허용한다. `CLiveFrameInputs`는 UI 이전 색을 독립 텍스처에 복사하고, NDC 깊이와 카메라의 현재→이전 재투영 및 색상 패치 비교 결과를 R32F/RG16F로 만든다. 프레임 번호 누락·크기·레벨·급격한 시점 변경은 이력을 끊는다. `CGraphic_Device`는 이 세 텍스처와 UI 완료 색을 같은 실프레임에 묶는다. D3D11On12에서 빌린 자원과 전용 D3D12 direct queue의 fence를 사용해 등록된 XMX 생성기에 GPU 명령을 제출한다. 생성 출력은 순서대로 flip Present하고 실제 색을 복원해 마지막으로 표시한다. 입력 처리와 서버 시뮬레이션은 실제 프레임에서만 계속 진행한다.

독립 GPU readback에서 동일 깊이의 정적 장면 카메라 변위 +3px를 8,000개 픽셀에서 검증했다. 영상에서 오른쪽으로 8px 움직인 전경의 현재→이전 벡터는 내부 1,600픽셀 모두 −8px였고 배경 1,536픽셀은 0이었다. RTX 4070 D3D11, WARP, 같은 카드의 D3D11On12에서 reset, resize, NaN 깊이 격리와 기존 compute 바인딩·상수 버퍼 범위 복원을 확인했다. 이 Direct3D11 검사에는 경고·오류가 없었고, 하부 D3D12 디버그 레이어는 최초 버퍼 생성 시 상태를 COMMON으로 처리한다는 ID 1328을 5회 기록했다.

제품 입력과 실제 v3 provider, DXGI flip 스왑체인을 묶은 오프스크린 검사에서 640×360의 2배가 연속 2/2/2회, 800×448로 resize한 3배가 3/3/3회, 해제 후 1회 제출됐다. 별도 포화 조건에서는 3/2/3회였다. 1280×720의 6배에서 연속 3묶음 모두 6회 Present가 S_OK였고 각 묶음의 6장 해시가 달랐다. 검사한 불투명 HUD 1,600픽셀은 18장 모두 유지됐다. 실제 게임의 반투명 UI·투명 이펙트·빠른 장면 전환 화질은 사용자가 확인한다. F1 측정치는 단조 시계 구간의 실 render/s와 성공한 DXGI 제출/s다. 모니터 스캔아웃·지연을 뜻하지 않는다.

1920×1080에서 2·3·4·5·6배별 GPU 생성기 명령 시간 중앙값은 각각 1.4485 / 2.2574 / 3.2640 / 3.8758 / 4.6879ms였다(각 4표본). 게임 본체와 Present 시간은 별도다. 초기화 중 종료·재시작과 정상 모델 복원을 확인했다. 고장 주입에서 Release가 멎으면 기능 해제 뒤 실제 프레임은 계속 표시하고 최종 종료가 5초 뒤 ERROR_TIMEOUT으로 끝났다.

## G05 남은 그래픽 범위

월드 전체의 DLSS-SR/DLAA는 별도 구현이 필요하다. 이 PC에서 NGX Quality/DLAA는 native D3D11 및 D3D12 장치로 실제 evaluate/readback에 성공했다. D3D11On12의 ID3D11Device를 NGX의 D3D11 입구에 전달하면 SuperSampling_Available=0이었다. 월드 SR에는 내부 해상도와 제품 UI 해상도 분리, jittered 월드 투영·unjittered picking, HDR 입력 단계에서의 시간축 이력 관리가 필요하다. 현재 제품의 DLSS/DLAA 및 DXR 가동 범위는 선택한 정적 메시다.

저장한 F1 프레임 쌍은 별도 D3D12 장치에서 NGX로 평가할 수 있다. 베른 SL04의 실제 배치 12개와 WModel 기하 18,914면에 원래 TRS와 0.01 preScale을 적용해 두 시점의 색과 깊이를 렌더했다. 단순화한 재질로 만든 이 표본에서 RTX 4070의 DLAA(640×360)와 DLSS Quality(640×360 → 960×540)가 각각 두 장을 평가했고 FP16 픽셀을 읽었다. 별도로 카메라 컷 시 이력 reset을 확인했다. 플레이 중 실시간 월드 SR과 사용자가 직접 녹화한 장면의 화질은 검증 범위 밖이다. [캡처 재평가 명령](../../../Tools/RenderingPipeline/NgxModelPreview/README.md) · [베른 표본과 GPU 결과](../../../CrimsonDesert/LostArkTemporal/Bern-SL04-NGX-replay.png) · [검증 수치](../../../CrimsonDesert/LostArkTemporal/Bern-SL04-NGX-replay-receipt.json)

첨부 #3의 DLSS-NR은 공개 Streamline 2.14.16과 RTX 4070에서 feature ID 1004가 eErrorFeatureMissing(31)였다. 같은 장치에서 SR 조회는 성공했다. 스크린샷에 등장한 NR 디테일 조정과 driver preset, 환경별 식생·하늘·날씨 셰이더를 월드에 동일한 조절기로 노출하지 않았다. [실측과 릴리스 목록](../../../CrimsonDesert/build-26480954/render-options/dlss-nr/NR_공식SDK_검증.md)

## G06 빌드와 사용자 확인

정본 Product runner로 Debug PASS(153.144초), Release PASS(150.427초)를 확인했다. 네 프로젝트의 정상 증분 compile/link/배포 후 각 보고서의 missingRuntimeInputs와 invalidRuntimeInputs는 모두 0이었다. 이 PC의 영수증은 `out/BuildPipeline/runs/20261109T174930118Z-debug-product.json` 및 `out/BuildPipeline/runs/20261109T175200981Z-release-product.json`이다. 제품 실행 파일은 `Client/Bin/Debug/Client.exe`와 `Client/Bin/Release/Client.exe`다. 변경한 Engine/Client 프로젝트·filters XML, provider pin JSON과 Python 구문, 프로젝트 등록·파일 경로 및 `git diff --check`도 확인했다. 빌드에는 기존 shader/deprecated Effects 및 인코딩 경고가 포함됐다.

상세 학습 기록은 [배치·실행 코드·수식 가이드](2026-11-10_CRIMSON_CODE_MATH_GUIDE.md)에서 읽을 수 있다. 로컬 모드 준비와 재현용 외부 GPU host는 XMX와 NGX의 개별 안내를 따른다. GPU/자료 연구 결과는 개인 PC의 `CrimsonDesert` 연결에서 열 수 있다.

사용자 화면 확인 경로는 [CLAUDE의 Debug 렌더링 미리보기](../../../CLAUDE.md#debug-렌더링-미리보기와-그래픽-장치-선택)에 있다. GPU 수치 검사는 독립 프로세스에서 실행했다. Client UI와 실제 플레이 화면 판정은 사용자 확인이 남아 있다.
