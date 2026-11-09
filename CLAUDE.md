# CLAUDE.md

이 파일은 Claude Code(claude.ai/code)가 이 저장소에서 작업할 때 참고하는 LostArk 코드베이스 설명이다.
공통 에이전트 행동 규칙의 정본은 `AGENTS.md`이며, 작업 시작 시 먼저 읽는다.
Engine/Client의 코드 작성·소유권·DLL 경계는 [LostArk Engine 컨벤션](.md/TEAM/LOSTARK_ENGINE_CONVENTIONS.md)을 따른다. 편집용 스니펫은 [CodeStudy/Snippets](CodeStudy/Snippets/README.md)에 있다.
계획서·설계서 요청은 `AGENTS.md`의 규칙 파일 탐색 순서를 따르고 `.md/GB/<MM-DD>/`에 PLAN/RESULT 문서를 작성한다.
LostArk 맵 에셋 검색·추출·`.wmodel` 변환·MapTool 적용 작업은 `.md/GB/07-29/2026-07-29_LOSTARK_MAP_ASSET_EXTRACTION_RUNTIME_RESULT.md`를 먼저 읽는다.
모든 오브젝트의 추출·변환·파생 모델 적용은 `.md/GB/렌더링이펙트복원V2.md`의 재질·환경 입력 공통 절차와 `Tools/ModelAssetConverter/README.md`를 함께 따른다. geometry/D/N/S 변환과 native 재질·IBL/BRDF·장면 조명 연결을 구분하며, 데이터 계약은 `.md/TEAM/AREA_DATA_LAYER_GUIDE.md`를 사용한다.
팀 맵 재추출 명령은 `Tools/LevelPlacementExtractor/README.md`의 공통 순서를 따른다. placement schema3의 source visibility, 공통 cook의 WModel 추가 채널, `extract_source_map_material_parameters.py`와 `extract_ue3_texture_mips.py`, `build_source_map_materials.py`의 재질 입력·필드별 coverage를 기존 scene builder와 Area publisher에 연결한다. 이름 기반 숨김이나 out 전용 복원 스크립트를 새 추출의 기본 경로로 사용하지 않는다.

@AGENTS.md

모든 세션은 작업 전에 `AGENTS.md`, 이 문서, `.md/GB/gotchas.md`, 있으면
`.md/GB/gotchas.local.md`, `.md/TEAM/README.md`, 대응 PLAN/RESULT를 읽는다. Artist F와
Client Effect 결과의 화면 조작·판정은 사용자 전용이며 아래 경계를 따른다.

## 프로젝트 개요

**LostArk** — C++로 직접 작성한 DirectX 11 3D 게임 엔진 프레임워크와 그 위에서 동작하는 클라이언트. **여러 명이 함께 작업하는 팀 프로젝트**이며, 엔진은 DLL로 빌드되어 클라이언트 EXE가 이를 링크해 사용한다.

혼자 쓰는 저장소가 아니다. 아래 "팀 협업 규칙"을 빌드/아키텍처만큼 중요하게 다룰 것.

## 팀원 최초 세팅

새 팀원이나 새 PC는 다음 순서로 시작한다.

```powershell
git lfs install
git clone <repository-url>
Set-Location LostArk
git lfs pull
```

팀장이 전달한 runtime 리소스를 `Client/Bin/Resources/{Fonts,Character,Deploy,Effect,Map,Sound,UI}` 물리 폴더에 둔다. 이 물리 트리는 Git이 추적하지 않는다. 빌드된 EXE/DataFiles를 다른 PC에 전달하는 portable 배포본과 기존 저장소용 runtime 설치기는 `.md/TEAM/RUNTIME_BUILD_DELIVERY_GUIDE.md`에서 구분한다. Resource pack 자체를 ZIP manifest나 Git 정본으로 승격하지 않는다.

배포 ZIP을 설치하고 그 배포본을 실행만 할 때는 설치 안내의 `Client (no build)` 바로가기를 사용한다.
Portable ZIP은 전체 압축 해제 후 최상위 `LostArk.exe`를 사용한다. 선택한 기존 폴더에서는
Resources만 읽고, EXE/DLL/CSO와 Data/DataFiles는 압축 해제한 배포본을 사용한다.
Portable에는 Resources·PNG나 기존 저장소를 덮어쓰는 설치기를 포함하지 않는다.
ZIP의 EXE/DLL/CSO는 실행용이며 다른 PC의 OBJ/PCH/증분 추적 기록을 제공하지 않는다.
소스를 수정해 개발할 때는 아래 Debug 제품 빌드를 실행한다. 게시된 `Client/Bin/DataFiles`, `Server/Bin/DataFiles`는 Git으로 함께 받는다. 받은 snapshot이 현재 소비 schema와 맞고 저작 정본을 수정하지 않았다면 전체 publish를 반복하지 않는다. 실행 데이터 누락·이전 schema가 확인되면 아래 명시 publisher 명령으로 해당 domain만 복구한다.

```powershell
powershell -ExecutionPolicy Bypass -File Tools/Build/Invoke-BuildAndRegression.ps1 `
  -Configuration Debug
```

팀 문서의 단일 입구는 `.md/TEAM/README.md`다. 역할별 시작 파일과 금지 경계는 그 폴더의 `TEAM_GAMEPLAY_INTERFACE_HANDBOOK.md`, Area별 optional layer와 MapTool 지원 범위는 `AREA_DATA_LAYER_GUIDE.md`를 따른다.

## 빌드

**Visual Studio 2022**에서 `Framework.sln`을 연다. 기본 Solution Build는 아래 제품 네 프로젝트만 빌드한다. 하네스 프로젝트는 솔루션에서 열람·개별 빌드할 수 있지만 명시적인 검증 profile 없이 제품 CPP를 다시 컴파일하지 않는다.

- `Shared\Default\Shared.vcxproj` — Client/Server 공용 protocol 계약
- `Engine\Default\Engine.vcxproj` — `Engine.dll` + `Engine.lib` 생성
- `Client\Default\Client.vcxproj` — 게임 EXE 생성, `Engine.lib`에 링크
- `Server\Default\Server.vcxproj` — 서버 권위 world/room 실행 파일
- `Tools\NetworkProtocolHarness\Default\NetworkProtocolHarness.vcxproj` — protocol 회귀 하네스
- `Tools\BossToolTests\Default\BossToolTests.vcxproj` — 발탄·쿠크 보스 도구의 명령 상태·문서·그래프·연출 계약을 검사하는 콘솔 테스트. 설명과 VS 필터 안내: `Tools/BossToolTests/README.md`
- `Tools\PointLightFalloffContractHarness\Default\PointLightFalloffContractHarness.vcxproj` — Engine Deferred compiled shader 소비 계약 하네스

(`Engine\External\imgui\examples\*`의 vcxproj들은 ImGui 원본에 딸려온 샘플이며 솔루션에 포함되지 않는다. 건드리지 않는다.)

EffectRender 광역 프로젝트는 퇴역했다. V2 document stage/commit과 resource-root 경계는
`Tools\EffectToolV2` focused contract가 검증하고, `Test-CompiledShaderClosure.ps1`는
`Tools\RenderingPipeline\ProductEffectShaderWarpProbe.cpp` 한 파일만 임시 컴파일해 현재 Product의
V1/V2 CSO를 WARP로 draw/readback한다. 이 probe는 Client 제품 CPP나 영구 프로젝트/cache를 만들지 않는다.

### 제품 빌드와 기능 확인

```
Product: Engine → Shared → Server → Client (SDK·shader·runtime DLL 배포 포함)
기능 확인: 변경한 입력·저장·재로드 → 사용자 실제 아레나 재생 확인
```

기능별 반복에는 필요한 최소 컴파일을 사용한다. 화면과 재생 결과가 예상과 다르면 사용자의 관찰을
바탕으로 animation benchmark와 해당 family를 조정한다. JSON parse 및 실패 시 기존 항목 보존은
유지한다. 에이전트는 Client를 자율 실행·조작하지 않으며 광역 진단은 사용자가 요청할 때만 실행한다.

| 이번에 변경한 입력 | 필요한 처리 | 결과 확인 |
|---|---|---|
| 위치·개수·offset 등 JSON 저작 데이터 | 최신 저장본 기준 병합·검증 후 해당 domain Publish; 실행 중 데이터 로드는 별도 단계 | Client 종료·C++/FX 컴파일은 데이터 파일 반영의 조건이 아님 |
| CPP 또는 헤더 | 같은 설정의 Product `Build`로 필요한 OBJ 재컴파일·링크 | 변경·누락이 없는 셰이더와 유효한 tracking은 재사용 |
| HLSL/HLSLI·FX 옵션·shader project 등록 | Product `Build`가 실제 include/command 의존성에 따라 CSO 갱신 | 공통 include 변경은 여러 FX에 영향을 줄 수 있음 |
| 받은 runtime ZIP을 실행만 함 | 설치 후 실제 target을 확인한 no-build 바로가기 실행 | 최초 VS Build가 생략된다는 보장은 아님 |

독립 Engine shader 추가 시 Engine FxCompile뿐 아니라 Client의 `DeployClientCompiledShaders` 목록과
`Tools/Build/BuildDomains.json`의 product outputs·deploymentPairs에 CSO를 등록한다. Product 후
Engine와 실제 Client 실행 폴더의 CSO가 동일한지 확인한다.

외부 데이터 반영은 [AGENTS.md](AGENTS.md)의 편집 보존·적용 승인 정책을 따른다. 준비·검증 후
최종 저장본 기준의 적용 승인은 한 번만 확인하며, 이미 받은 승인을 다시 묻지 않는다.
최신 저장본의 필드 병합과 hash/freshness 검사는 유지한다. 파일 반영은 실행 중 도구의 draft나
캐시를 자동 reload하지 않는다. 필요한 Reload·재접속·Server 재시작은 해당 소비 계약에 따라
안내하며, 데이터 파일 반영을 위해 Client 종료를 요구하지 않는다.

`F5`와 `Ctrl+F5`는 모두 VS의 최신 여부 확인과 Build를 유발할 수 있다. 이미 Product 빌드가
끝난 결과만 확인할 때는 `Client/Bin/<Configuration>/Client.exe`를 가리키는 no-build 바로가기를
사용할 수 있다. 직접 실행의 작업 디렉터리는 `Client/Default`다. Server host는 해당 Server도
준비해야 하며 다른 팀 PC는 공유 LAN Server를 사용한다. 바로가기를 실행하는 것은 재설치가 아니다.
설치기를 다시 실행하면 ZIP의 EXE/DLL/CSO와 DataFiles로 로컬 수정 결과를 교체할 수 있다.

그래픽 장치는 Debug/Release 모두 DXGI의 `HIGH_PERFORMANCE` 순서로 하드웨어 GPU를 선택한다.
해당 API나 후보 장치를 사용할 수 없으면 기존 기본 하드웨어 경로로 돌아가며 WARP는 명시 요청만 사용한다.
실제 선택 결과는 `Client/Default/ClientStartup.user.log`의 같은 PID `Graphics.Adapter` 행에서
GPU 이름·Vendor/Device ID·LUID·feature level·메모리 용량을 확인한다. Windows GPU 선호 설정이나
GPU 번호만으로 실제 실행 장치를 판정하지 않는다.

Debug와 Release 바이너리는 서로 덮어쓰지 않도록 구성별 폴더에 생성한다.

- Engine: `Engine\Bin\Debug\`, `Engine\Bin\Release\`
- Client: `Client\Bin\Debug\`, `Client\Bin\Release\`
- Engine import library: `EngineSDK\lib\Debug\`, `EngineSDK\lib\Release\`

정본 runner는 `UpdateLib.bat`을 별도로 호출하지 않는다. `Client.vcxproj`의
`PrepareEngineSdk`, `DeployClientCompiledShaders`, `DeployClientRuntimeDependencies`가 선택한
구성의 Engine 산출물로 `EngineSDK\`와 Client runtime 폴더를 한 번만 갱신하는 단일 소유자다.
`PrepareEngineSdk`는 `FxExport;FxCompile;ClCompile` 전에 실행되어 공유 HLSLI도 Client 셰이더 컴파일보다 먼저 갱신한다.
`UpdateLib.bat`은 수동 호환용 보조 명령일 뿐 정본 자동화 단계가 아니다.

Artist native 셰이더는 입력 선언·공통 helper·설치 program 목록을 분리한다. Mesh/Particle wrapper는
`Shader_EffectArtistNativeSelectedGroup<ID>.hlsli`를 선택하고 생성기는
`Tools/EffectPipeline/native_shader_dispatch.py`의 expand/write 경로로 필요한 파일만 갱신한다.
Native ModelCue는 AnimMeshBinary 기본 FX가 소유한다. pass의 `ProgramVariantPass` annotation은
0=일반 variant, 1=기본 FX, 2=해당 variant에서 사용 불가이며, CShader가 이 계약을 검사한다.
SourceGroup은 native 입력 ABI만 유지하고 무관한 ModelCue 계산을 컴파일하지 않는다.
SourceCharacter의 표면·광원 program과 pass 번호, 변수 타입·input signature 검사는 유지한다.

- `Engine\Public\*.*` → `EngineSDK\inc\`
- `Engine\Bin\<Configuration>\*.lib` → `EngineSDK\lib\<Configuration>\`
- `Engine\ThirdPartyLib\*.lib` → `EngineSDK\lib\`
- `Engine.dll`, `fmod.dll`, 구성에 맞는 `assimp-vc143-mt(d).dll`, PhysX/PhysXCommon/
  PhysXFoundation 구성별 DLL → `Client\Bin\<Configuration>\`
- `Engine\Bin\<Configuration>\Shader_Cell.cso`, `Shader_Deferred.cso` →
  `Client\Bin\<Configuration>\`
- `Engine\Bin\ShaderFiles\*` → `EngineSDK\hlsl\` → `Client\Bin\ShaderFiles\`

Client 빌드는 Client가 소유하는 `Shader_*.hlsl`을 같은 구성의 module-adjacent `Shader_*.cso`로
생성한다. 제품 런타임은 이 CSO만 `D3DX11CreateEffectFromMemory`로 열며 HLSL source compile로
fallback하지 않는다. 누락·빈 파일·손상 bytecode·technique/pass/input-layout 불일치는 즉시 실패한다.
`Tools/Build/Test-CompiledShaderClosure.ps1 -Configuration <Debug|Release>`는 Engine/Client 프로젝트의 활성
producer와 Client/Effect/PointLight 소비 복사본의 존재 및 SHA-256 일치를 검사한다. CSO는 빌드
산출물이므로 Git에 커밋하지 않는다.

Effect Mesh/Particle은 `Client/Public/Effect_ShaderFamily.h`의 실행 표로 분리된다.
기존 native 계약을 통과한 profile만 해당 재질군·구간의 CSO를 선택한다. 큰 native 재질군의
함수 본문은 구간별 HLSLI가 소유하므로 한 구간 편집은 그 include를 사용하는 FX만 재컴파일한다.
Native FX는 원본 재질 계산만 포함하고, 범용 typed/reconstructed backend의 우선순위는 Generic FX가
소유한다. Native 준비 상태에 범용 backend flag가 함께 켜지면 실패하며 자동 fallback하지 않는다.
공통 carrier/helper를 편집하면 그 공통 입력에 의존하는 FX가 함께 갱신된다.
쿠크 native 프로그램도 64 ID 구간별 물리 HLSLI와 필요한 Mesh/Particle FX로 나눈다.
`Tools/EffectPipeline/install_kouku_gate1_native_shaders.py`가 include·dispatch·실행 표와
project/filter 등록을 함께 갱신하며 내용이 같은 파일은 다시 쓰지 않는다. 원본 native ID,
수식·carrier guard·패스 상태를 유지하며 큰 단일 구간으로 다시 합치지 않는다.
Engine과 Client의 공용 `Tools/Build/ProductToolchain.props`는 `MultiProcFXC=true`,
`MultiProcMaxCount=4`를 Microsoft.Cpp props보다 먼저 기본값으로 설정하며 사용자가 명시한
MSBuild 값은 보존한다. 기존 C++ PCH와 `/MP8`은 유지하고 FX만 병렬화하며 C++/MIDL의
UseMultiToolTask를 일괄 변경하지 않는다. 변경 없는 일반 Build는 기존 FX tracking을 재사용한다.
실행 시에는 기존 device별 공유 Effect renderer Core가 CSO를 준비하며 draw 중 생성·컴파일하지 않는다.

`EngineSDK\`는 `.gitignore` 대상이다. **clean clone에서 Engine 산출물 없이 Client부터 빌드하면 반드시 실패한다.** 정본 runner는 Engine을 먼저 빌드하고 마지막 Client 빌드의 `PrepareEngineSdk`가 SDK를 준비하므로 중복 복사나 병렬 race를 만들지 않는다. x64 Debug/Release 제품 프로젝트는 `/MP`를 사용하되 이 dependency 순서는 그대로 유지한다.

### C++ 수정·병합 빌드 범위

제품 네 프로젝트의 x64 Debug/Release는 `Tools/Build/CppCompilation.props`를 공유하고,
`Tools/Build/PCH.h`로 각 IntDir에 별도 PCH를 생성한다. 표준 라이브러리만 포함하며 게임·저작·렌더 설정
헤더를 넣지 않는다. 컴파일 옵션이 다른 최적화 CPP와 외부 구현은 PCH를 사용하지 않는다.
반복 사용되는 `<filesystem>`, `<set>`, `<sstream>`도 공용 표준 PCH에 포함한다.
PCH 내용이 바뀐 commit을 처음 빌드할 때는 관련 OBJ가 한 번 다시 컴파일되는 것이 정상이며,
그 뒤 변경되지 않은 PCH를 재사용한다. 공용 gameplay/packet 헤더를 PCH에 넣어 전체 재빌드
범위를 늘리지 않는다.
C++ worker 기본은 논리 CPU 수와8 중 작은 값이고 명시한 `CL_MPCount`가 우선한다.
runner의 `-MaxCompilerProcesses`로 한 실행만 지정할 수 있다.

`Engine_Defines.h`는 Assimp/DirectXTK/FX11/DirectInput과 전체 `Engine_Struct.h`를 일괄
포함하지 않는다. 초기화·렌더 설정·정점·애니메이션 선언을 사용하는 파일은 해당 도메인
헤더를 직접 포함한다. `GameInstance.h`의 렌더 반환값을 실제로 소비하는 CPP도 렌더 타입
정의를 포함한다. 헤더 대응표와 신규 CPP/PCH 사용 규칙은 `Tools/Build/README.md`를 따른다.

SourceCharacter 재질 packing의 공개 API는 `Client/Public/SourceCharacterMaterialParameters.h`,
구현 정본은 `Client/Private/SourceCharacterMaterialParameters_Generated.inl`이며 대응 CPP가
한 번 컴파일한다. 생성기·publisher는 구현 정본을 읽고 공개 헤더에 큰 inline 함수를 다시
생성하지 않는다. SourceCharacter HLSL의 함수와 dispatch case는 같은 Base/Light Group leaf가
소유한다. 기존 그룹의 새 program은 해당 leaf만 바꾸며, 새 그룹은
`SourceCharacterProgramRegistry.h`와 `source_character_registration.py`의 같은 범위 정책,
FX producer·프로젝트·배포를 함께 갱신한다.

일반 Product 결과는 OBJ/PCH/CSO의 크기·수정 시각 변화와 설정 변화를 기록한다. 이 수치는
실제 출력 쓰기이며 실패한 컴파일 시도 수나 내용 hash가 아니다. 빌드 실패도 실행한 단계와
실패 이유를 같은 결과 JSON에 남긴다. 병합 후에는 정상 Build의 의존성 추적을 사용한다.

### 정리 스크립트

- `CleanBuild.bat` — `.vs`, `EngineSDK`, Engine/Client의 Debug·Release 산출물과 각 프로젝트의 `x64` 중간 산출물 삭제
- `CleanBuildV2.bat` — 위와 동일하며 이전 공용 출력 구조가 남긴 root exe/dll/pdb도 정리한다. `Resources`, `DataFiles`, `ShaderFiles`는 보존한다.

정본 자동화는 `Tools/Build/Invoke-BuildAndRegression.ps1`이며 기본은 `Product`다. 일반 컴파일은 publisher, oracle, 전체 source/resource 해시, CSO WARP probe, Server harness를 실행하지 않는다. `-Profile Core`와 `-Profile FullDiagnostic`은 사용자가 광역 진단을 요청할 때 선택할 수 있는 옵션이며 기능 완료나 커밋의 필수 조건이 아니다. Product 결과와 단계별 시간은 `out/BuildPipeline/runs/*-product.json`에 기록한다. `-SkipBuild`는 컴파일을 생략하고 배포 경로만 확인하는 옵션이며 현재 소스의 빌드 완료 증거로 쓰지 않는다.

runner의 `-MSBuildPath`는 명시한 설치를 선택한다. 지정하지 않으면 개발 환경의
`MSBUILD_EXE_PATH`, `VSINSTALLDIR`, PATH를 우선하고, 일반 터미널에서는 vswhere로
Preview를 포함한 최신 설치 완료 C++ 도구의 amd64 MSBuild를 찾는다. C++와 SDK 도구의
host는 x64로 맞춘다. IDE와 반복 빌드에 같은 설치를 사용하고 Product 결과의 toolchain과
프로젝트 전후 lastbuildstate를 확인한다. toolchain·SDK·host 변경은 소스 변경 없이도 전체
재컴파일을 유발할 수 있다. `-BuildLogDirectory <경로>`를 지정한 실행에만 프로젝트별
MSBuild binary/diagnostic 로그를 추가하여 재컴파일 원인과 작업 시간을 확인한다.

에이전트는 일반 수정·pull·merge 확인에 `/t:Build`를 사용한다. `Rebuild`, CleanBuild 또는
중간 산출물 삭제를 속도 문제의 첫 대응으로 사용하지 않는다. 소스가 안 바뀌었는데 FX가 다시
컴파일되면 기존 결과의 `toolchain`, `projectStateBefore/After`, `trackingStateChanged`,
`outputChanges`와 FX command/read/write tlog를 먼저 비교한다. 현재 lastbuildstate만으로 과거
실행 원인을 확정할 수는 없다. 도구 구성, compiler 옵션, IntDir/OutDir, 의존 include의 실제 변경과
출력/추적 파일 누락을 구분한 뒤 필요한 빌드 한 번에만 상세 로그를 붙인다. 처음부터 대형 shader
재빌드나 전체 하네스를 진단 전제로 붙이지 않는다. `CSO 쓰기 0`은 기존 출력 재사용 결과이고,
최초 빌드나 shader 변경 빌드가 같은 시간에 끝난다는 뜻은 아니다.

### Publish와 Git 전달

Save는 `Data/`의 저작 정본을 저장한다. Publish는 그 정본을 읽어 schema·stable ID·참조를 검증하고, 필요한 projection·navigation bake·직렬화를 수행한 뒤 `Client/Bin/DataFiles`, `Server/Bin/DataFiles`에 실행용 snapshot을 게시한다. C++/HLSL 컴파일은 별도 단계다. publisher는 실행 중 Server의 메모리나 Client 편집 draft를 자동 갱신하지 않는다.

게시된 실행 데이터는 Git으로 함께 전달한다. 정본·publisher·소비 schema를 수정한 작성자는 변경한 domain만 게시·검증하고 대응 출력을 같은 PR에 포함한다. bootstrap과 world/navigation 및 presentation 참조 파일도 포함한다. Map의 `.mapassets`·`.mapplacements`는 기존 Git LFS 규칙을 사용한다. 받는 PC는 같은 commit과 LFS 실물을 받아 이 snapshot을 사용하므로, 로컬 정본을 바꾸지 않았다면 pull할 때마다 전체 publish나 navigation bake를 반복하지 않는다.

일반 컴파일은 실행 데이터를 재생성하지 않는다. Client/Server pre-build publisher는 `LostArkPublishRuntimeData=true`일 때만 동작하며 기본값으로 켜지 않는다. 누락·오래된 schema가 확인되면 해당 publisher로 복구한다. 예를 들어 아이템만 잘못됐으면 `powershell -ExecutionPolicy Bypass -File Tools/GameplayPipeline/Publish-ItemCatalog.ps1 -Mode Publish`를 실행한다. 여러 domain의 최초 준비나 전체 실행 배포본 생성이 필요할 때는 다음 owner 명령을 사용한다.

```powershell
powershell -ExecutionPolicy Bypass -File Tools/Build/Invoke-BuildDomainOwner.ps1 -Owner Server
powershell -ExecutionPolicy Bypass -File Tools/Build/Invoke-BuildDomainOwner.ps1 -Owner Client
```

정본 Product runner는 compile/deploy 뒤 필수 runtime 파일의 존재와 Items·Valtan ClearRewards의
현재 정본 대비 게시 내용을 읽기 전용으로 검사한다. 두 publisher의 `CheckPublished`는 schema와
전체 생성 행을 비교하며 파일을 재게시하지 않는다. Navigation은 게시된 영역 목록이 참조하는
기본·세부 격자의 파일 길이와 필수 policy/blocker 헤더도 검사하며 bake나 publish는 실행하지 않는다.
결과의 `missingRuntimeInputs`,
`invalidRuntimeInputs`, `runtimeDataChecks`를 확인한다. 컴파일 `PASS`와 실행 데이터 준비 상태는
별개이며 다른 domain의 전체 내용 검증이나 실제 Server 시작 성공을 대신하지 않는다.

```powershell
powershell -ExecutionPolicy Bypass -File Tools/GameplayPipeline/Publish-ItemCatalog.ps1 -Mode CheckPublished
powershell -ExecutionPolicy Bypass -File Tools/ValtanPipeline/Publish-ValtanClearRewards.ps1 -Mode CheckPublished
```

불일치는 해당 명령의 `-Mode Publish`로 복구하고 변경된 출력을 같은 PR에 포함한다.
`BuildDomains.json`의 진단 profile과 명시 owner는 기존 receipt를 재사용하지만 기본 Product는
전체 domain 게시 그래프를 실행하지 않는다. Client 작업 디렉터리는 `Client/Default`다.
`BuildDomains.json`의 `composition.presentation` domain은 명시 publish/Core/FullDiagnostic에서 Boss
Composition과 Arena Sequencer source graph를 검증하고, resolved Client read model 4개와 publish receipt
하나를 생성한다. 이 domain은 Server gameplay bootstrap이나 runtime Hot Reload를 대신하지 않는다.

같은 working tree에서 Visual Studio와 자동화 빌드/publisher를 겹쳐 실행하지 않는다. 선언과 정의가 일치하는데
`LNK2019`가 발생하면 broad clean보다 먼저 선택한 `Configuration|Platform`의 evaluated `IntDir/OutDir`와 provider
`.obj`의 정의 심볼을 확인하고, 해당 translation unit만 강제 재컴파일한다. `LNK1104`, `MSB3021`, `MSB3027`의
대상이 EXE/DLL이면 실행 중 출력물 잠금이므로 compile 성공과 최종 link 실패, 실행 중인 이전 바이너리를 분리해
보고한다. 실제 EXE/DLL 링크·교체가 실행 중 해당 출력물의 점유로 막힐 때만 그 프로세스 종료가
필요하다. 이 파일 잠금 조건을 데이터 병합·Publish의 Client 종료 조건으로 확대하지 않는다.

Loader worker에서 호출되는 shader/model/navigation/camera/character/part/Valtan factory는 modal dialog를 띄우지 않고 실패를 반환한다. 종료 시 cooperative cancellation과 `CancelSynchronousIo`를 순서대로 시도한다. 그래도 10초를 넘기면 `TerminateThread`로 손상된 process를 계속 실행하지 않고 `ERROR_TIMEOUT`으로 process fail-fast한다. smoke harness는 조기 종료나 report 누락을 실패로 판정한다.

## 렌더링 옵션 정본

렌더링 옵션은 팀장이 조율·관리한다. 현재 팀장의 저장값이 정본이며 모든 에이전트와 팀원은 임의 복원·기본값 적용·전수 덮어쓰기를 하지 않는다. 특히 쿠크 Mario1~4의 FXAA/anti-aliasing OFF를 유지한다. 변경 권한 경계는 `AGENTS.md`의 렌더링 옵션 정본과 변경 권한을 따른다.

마하라카 `LV_OCN_EVENTIS_MHP`는 `scene.maharaka.source-day.v1`과 그 섬 환경 volume을
사용한다. 원본 PS의 전역/지역 조명·안개·후처리를 구분하고 셀피 환경은 일반 화면에
적용하지 않는다. local33광원은 기존 RNM에 구워진 입력이므로 `UNBAKED` receiver로
중복 가산을 막는다. 조명·LUT의 물리 경로는 `Resources/Map/Lighting/Maharaka`이며
다른 맵의 quality override와 전역 렌더링 튜닝은 독립적으로 유지한다.

품질·scene/region 정본은 `Data/Rendering/Authored/RenderingProfiles.json`이다. 베른의 기본 진입 프로필 `scene.bern.neutral-day.v1`은 `fog.enabled=false`가 정본이며 지역 안개도 이 scene gate를 따른다. 날짜 기준 복원이나 병합 후에도 OFF를 유지한다. 쿠크의 실제 base는 `scene.koukusaydon.g1.base.v1`이며 그 `qualityOverride`는 패턴 scene 전환에도 유지된다. source 비교 profile이나 region override를 수정할 때도 같은 팀장 저장값을 보존한다. `Tools/RenderingPipeline/Publish-RenderingProfiles.ps1 -Mode Publish`만 `Client/Bin/DataFiles/Rendering/RenderingProfiles.runtime.json`을 생성한다. 생성물을 수동 편집하거나 효과 수정에 무관한 렌더링 재설정을 끼워 넣지 않는다. 실행 중 draft·사용자 video 설정과 게시 파일은 서로 다른 수명이며 게시를 자동 Reload로 설명하지 않는다.

### Debug 렌더링 미리보기와 그래픽 장치 선택

기본 그래픽 장치는 D3D11이다. 같은 PowerShell에서 `$env:LOSTARK_GRAPHICS_BACKEND='d3d11on12'`를 설정한 뒤 Client나 Visual Studio를 실행하면 기존 렌더 호출을 D3D11On12로 제출한다. 기본 경로로 돌아갈 때는 그 셸에서 `Remove-Item Env:LOSTARK_GRAPHICS_BACKEND`를 실행하고 프로세스를 다시 시작한다.

Debug F1 → Rendering Workbench → Display Preview에서 세션 프로필을 선택해 현재 월드의 표시를 비교한다. Basic과 Color Grading은 기존 최종 합성의 노출·블룸 기여·명암·채도·렌즈 효과를 조절한다. Graphics → Meter HDR scene은 HUD 전 SceneHDR에서 로그 휘도를 측정하고 두 적응 시간과 EV 한계를 적용한다. 미리보기는 저작 프로필에 저장하지 않는다.

Debug F1 → World Scene Tool 또는 World Level Tool → Object Details에서 정적 LOD0 삼각형이 있는 모델과 mesh를 고른다. DXR 미리보기는 해당 메시의 1차 광선과 자체 그림자를 추적한다. DLAA와 DLSS Quality는 선택한 정적 메시를 독립 디바이스에서 평가한다. 선택형 NGX 미리보기를 처음 준비하는 PC는 NVIDIA 공식 DLSS SDK의 x64 Windows 릴리스와 `Tools/RenderingPipeline/NgxModelPreview/Install-NgxModelPreview.ps1 -SdkRoot <SDK 경로>`를 사용한다.

Display Preview → Graphics → Capture frame pair는 표시 UI 직전 월드의 연속 두 프레임에서 색·깊이·카메라 행렬을 기록한다. XMX 리플레이는 해당 캡처나 등록한 정적 모델 표본을 입력으로 받아 생성 프레임을 디스크에서 비교한다. 일반 D3D11의 Present는 실제 렌더링한 프레임을 표시한다. D3D11On12와 등록된 live provider를 갖춘 NVIDIA PC에서는 Debug Display Preview 또는 Release F1 Optimization Benchmark의 Live frame generation (XMX)에서 2~6배를 선택한다. 플레이 월드의 HUD 전 색·깊이·현재→이전 모션과 최종 UI 포함 색이 입력이다. 장면 전환·카메라 컷·resize 시 이력을 끊고 큐가 밀리면 여분의 중간 Present를 생략한다. 이 값은 세션에만 적용되며 서버 tick과 Reflex는 독립이다. 리플레이 설정 및 외부 의존성은 `Tools/RenderingPipeline/XmxReplay/Build-XmxReplay.ps1`과 `Tools/RenderingPipeline/Register-XmxReplay.ps1`를 따른다.

## 팀 협업 규칙

### 저장소 · 리소스 배포 정책

리소스가 세 갈래로 나뉘어 있다. 어디에 속하는지 먼저 확인하고 파일을 추가할 것.

| 종류 | 위치 | 배포 경로 |
|---|---|---|
| 소스 · 프로젝트 파일 | `Engine/`, `Client/`, `*.sln/.vcxproj/.filters` | Git 일반 추적 |
| 프로젝트 데이터 정본 | `Data/`의 catalog, imported, authoring, reference JSON/문서 | Git 일반 추적; 대용량 map 문서는 Git LFS |
| 필수 바이너리 입력 | `Engine/ThirdPartyLib/` | **Git LFS** (`.gitattributes` 패턴) |
| 게시된 실행 데이터 | `Client/Bin/DataFiles/`, `Server/Bin/DataFiles/` | publisher가 생성·검증하고 정본/schema 변경과 같은 PR로 Git 전달; 직접 편집 금지 |
| 런타임 리소스 · 쿠킹 산출물 | `Client/Bin/Resources/{Fonts,Character,Deploy,Effect,Map,Sound,UI}` | 팀장 Drive 관리 물리 폴더; Git 추적 금지 |

- clone 시 `git lfs install` 후 clone하거나, 이미 받았다면 `git lfs pull`을 실행해야 lib/DLL/DDS가 포인터가 아닌 실물이 된다.
- `Client/Bin/Resources/` 최상위에는 위 일곱 폴더만 허용한다. `Resources/LostArk`, `Models`, `Textures`, `SourceData` 래퍼를 다시 만들지 않는다.
- raw 추출물과 SourceData는 runtime Resources에 넣지 않는다. 팀장이 채택한 쿠킹 결과만 물리 폴더에 둔다.
- UI와 gameplay 설정 정본은 JSON이다. `.cfg`를 새로 만들거나 Resources에서 직접 읽지 않는다.
- 빌드 산출물(`exe/dll/lib/pdb/cso`), `.vs`, `EngineSDK`, `_work`, `out`, `imgui.ini`는 전부 ignore 대상이다. **커밋에 섞여 들어가지 않게 할 것.**
- 새 바이너리 자산은 Engine/ThirdParty 필수 입력이면 LFS 정책을 확인하고, Client runtime Resource면 Drive 물리 폴더에 둔다. `Client/Bin/Resources` 파일을 feature PR에 force-add하지 않는다.

### 브랜치 · PR

`main`이 정본이고, 작업은 별도 브랜치와 PR로 합친다. 사람 작업은 팀의 `feature/<주제>` 관례를 따르고 Codex 작업은 `codex/<주제>`를 사용한다. `main`에 직접 커밋하지 않는다.

### 프로젝트 파일(.vcxproj / .filters) 취급

- `.vcxproj`의 **설정(PropertyGroup, ItemDefinitionGroup, Import)과 고정 item은 사람이 관리하는 정본**이다.
- 소스 목록(`ClCompile`/`ClInclude`)과 `.filters`는 **물리 폴더 구조가 정본**이다. 새 파일에 필요한 항목만 등록하고 기존 필터를 재배치하지 않는다.
- 파일 추가/이동은 물리 경로를 먼저 정하고, 그에 맞춰 프로젝트에 등록한다. 남의 필터 구조를 임의로 재배치하지 않는다.

### 소스 파일 인코딩 — 중요

`Engine/`, `Client/` C++ 소스는 CP949, UTF-8(BOM 포함/미포함), ASCII가 혼재한다. 편집 전에 파일별 기존 인코딩을 감지하고 그대로 보존한다. 인코딩을 확신할 수 없는 기존 파일은 ASCII 구간만 최소 수정하며 파일 전체를 임의 변환하지 않는다. 새 C++ 파일은 UTF-8(BOM 없음)으로 저장한다. 새로 쓰거나 요청에 따라 보완하는 설명 주석은 한국어를 기본으로 하며, `AGENTS.md`의 코드 설명 원칙을 따른다. 인코딩 일괄 변환은 별도 합의 작업으로만 수행한다.

반대로 `.md/GB/**/*.md` 문서와 이 파일은 UTF-8이다.

### 작업 문서

`.md/GB/<MM-DD>/`에 `YYYY-MM-DD_주제_PLAN.md` / `_RESULT.md` 형식으로 작업 계획과 결과를 남긴다. 규모 있는 작업을 할 때는 기존 문서를 먼저 읽고, 같은 형식으로 남긴다.

## 아키텍처

### 서브시스템 소유권

`CGameInstance`는 `DECLARE_SINGLETON` 기반의 **싱글턴 파사드**로, 아래 엔진 서브시스템을 `unique_ptr` 멤버로 소유하고 외부 호출을 각 서브시스템으로 중계한다.

| 영역 | 클래스 | 역할 |
|---|---|---|
| 그래픽 | `CGraphic_Device` | DX11 device/context, 스왑체인, RTV/DSV |
| 입력 | `CInput_Device` | DirectInput 키보드/마우스 폴링, 입력 차단 게이트 |
| 사운드 | `CSound_Manager` | FMOD 재생 (`_WIN64` 한정) |
| 타이머 | `CTimer_Manager` / `CTimer` | 태그별 타이머, 프레임 델타 |
| 레벨 | `CLevel_Manager` | 현재 레벨 갱신/렌더, 레벨 전환 |
| 원형 | `CPrototype_Manager` | 레벨 인덱스별 프로토타입 등록소 |
| 오브젝트 | `CObject_Manager` | 레벨별 레이어 맵, 프레임 갱신 구동 |
| 렌더링 | `CRenderer` | 렌더 그룹 큐 |
| 파이프라인 | `CPipeLine` | View/Proj 및 역행렬, 카메라 위치 |
| 조명 | `CLight_Manager` | 광원 등록, 디퍼드 라이팅 렌더 |
| 폰트 | `CFont_Manager` | SpriteFont 텍스트 출력 |
| 렌더 타깃 | `CTarget_Manager` | RenderTarget/MRT 관리, 디버그 출력 |
| 피킹 | `CPicking` | 마우스 레이 피킹 |
| 그림자 | `CShadow` | 그림자 광원 행렬 바인딩 |
| 절두체 | `CFrustum` | 월드/로컬 공간 컬링 판정 |
| 물리 | `CPhysics_Manager` | PhysX scene, generation actor handle, fixed-step과 post-physics pose 동기화 |

`CCrashReport_Manager`는 `CGameInstance`의 생성·해제에 묶지 않는 정적 치명적 종료 기록기다.
`wWinMain`의 `Client::PrepareCrashReport`가 EXE 배치에서 `Client/Default/ClientCrash.user.log`
경로를 만들고 `Install`에 전달한다. 경로 문자열은 설치 중만 읽고 파일 handle과 종료 콜백은
Engine DLL 수명 동안 유지한다. 설치 실패는 게임 시작을 막지 않으며 terminate·SIGABRT에서만
기록한다. 일반 시작·정상 종료 로그나 모든 OS 예외를 포착하는 계약은 아니다.

`CWireBoxRenderer`도 `CGameInstance` 서브시스템이 아니다. `CTrigger_Box` 원형이 `Create`로
만든 렌더러를 복제본들과 `shared_ptr`로 공유하고 마지막 참조가 사라질 때 자원을 정리한다.
Client는 표시 여부·선택 색과 월드 OBB를 정하며 `Render(bounds, color, view, projection)`에
넘긴다. Engine은 DirectXTK의 Batch·Effect·입력 레이아웃을 내부에 보유하고 기존 `DX::Draw`로
제출한다. DirectXTK의 구현 헤더는 Engine CPP에서 포함하며 Client에는 Engine 타입만 노출한다.
공유 렌더러는 한 렌더 스레드에서 순차 호출하고 각 호출 안에서 Batch를 열고 닫는다.

렌더 그룹 순서(`RENDERGROUP`): `PRIORITY → SHADOW → NONBLEND → NONLIGHT → BLEND → UI`

### 오브젝트 · 컴포넌트 계층

```
CPrototype (추상, enable_shared_from_this)
├── CComponent (추상)
│   ├── CTransform            — 월드 행렬, 이동/회전 헬퍼
│   ├── CVIBuffer (추상)      — 정점/인덱스 버퍼 기반 클래스
│   │   ├── CVIBuffer_Rect / CVIBuffer_Cell
│   │   └── CVIBuffer_Instance (공통 인스턴싱 기반)
│   ├── CTexture              — SRV 배열, DDS/WIC 로딩
│   ├── CShader               — FX11 이펙트 래퍼
│   ├── CModel / CMesh / CMaterial / CBone / CAnimation / CChannel
│   ├── CCollider (+ CBounding_Sphere / _AABB / _OBB)
│   └── CNavigation / CCell
└── CGameObject (추상)
    ├── CContainerObject / CPartObject   — 파츠 조립형 오브젝트
    ├── CUIObject, CCamera
    └── [Client] CCharacter, CPart_Body, CPart_Equipment, CNpc,
                 CValtan, CDeployPropObject, CMapAssetObject,
                 CMapStaticBatchObject, CCamera_Free
```

### 프로토타입 패턴

- **`Create()`** → `unique_ptr<T>`. `CPrototype_Manager`에 보관되는 원본.
- **`Clone()`** → `shared_ptr<CPrototype>`. 레이어에 배치되는 실제 인스턴스.
- `Initialize_Prototype()`은 원본에서, `Initialize(void* pArg)`는 각 사본에서 호출된다.
- 프로토타입은 레벨 인덱스로 구분되며, `LEVEL::STATIC`(0)은 모든 레벨이 공유한다.

### 레벨 · 레이어

레벨은 `Client_Defines.h`의 enum이다.

```cpp
enum class LEVEL { STATIC, LOADING, LOBBY, CHARACTER_SELECT, BERN, VALTAN_ARENA, KOUKUSAYDON_ARENA, DEVELOPMENT, MAHARAKA, END };
```

시작 Level은 항상 `LOBBY`다. Lobby는 `Test`, `Character Select`, `Valtan`, `KoukuSaydon`, `Bern`, `Maharaka` 여섯 명령을 제공하고 `CLevelRegistry`가 각 `LEVEL`의 생성 함수, Loader 함수, map area와 load scope를 연결한다. 별도 실행 시나리오 catalog, 문자열 기반 Level 분기, direct `Change_Level` 호출을 추가하지 않는다. `Maharaka`는 Debug Lobby에서 `WORLD_ID::MAHARAKA` Server 승인을 받은 뒤 `LEVEL::MAHARAKA`로 들어가며, 2021 마하라카 파라다이스 섬 Area `LV_OCN_EVENTIS_MHP`를 `CLevel_Development` 셸(맵·follow camera·replication·controller)로 띄운다. 이 월드는 protocol 94부터 있다. 워터팡 경기 중 물총 무장은 Server가 계산해 protocol 118 `PLAYER_SNAPSHOT.isWaterpangArmed`로 복제하며, Client는 `bip001-prop3`에 물총을 달고 직업 무기를 숨긴다. 무장 중 Q/W/E/R은 직업 스킬 대신 `MaharakaWaterpangContract.h`의 물총 스킬표(Q 연발 샷 56900·W 물 폭탄 56910·E 이동속도 증가 56920·R 기본 사격 56930)를 쓰며, 같은 `C2S_USE_SKILL` 경로로 Server가 쿨타임·행동 길이·발사를 판정하고 이동은 잠그지 않는다. 각 플레이어의 마지막 발사(skill id와 시작 tick)는 protocol 122 `PLAYER_SNAPSHOT.iWaterGunSkillId/iWaterGunCastTick`로 복제된다. 피격은 HP 피해·냉기 중첩 없이 밀림을 적용하며, 워터팡의 사용자 지정 기본 넉백은 쿠크 레이저 기준 6m/242ms다. 원본 행의 밀림값과 구분하고 `Data/AI/MaharakaWaterpangAI.json` 및 AI Tool로 조절한다.
마하라카 Loader는 입장 class와 Waterpang AI의 Guard/Lance 두 class, 모코코12종의 head/outfit24개,
Shared NPC roster8종과 물총 모델·재질을 전투 전 준비한다. NPC 외형은 실제 right-hand 본에
`CPart_Equipment`를 사용하며 무장·숨김은 같은 Server snapshot을 소비한다. Resources가 없는
경우 로딩 단계에서 실패를 확인하며 경기 중 최초 model decode로 미루지 않는다.


`LEVEL::STATIC`은 전환 시에도 살아남는 영구 레벨이고, 나머지는 `Change_Level`에서 정리된다. `LEVEL::KOUKUSAYDON_ARENA`는 Lobby 버튼을 늘리지 않고 Debug Character Select의 typed Server transfer로 진입한다. 각 레벨 인덱스는 `map<wstring_t, shared_ptr<CLayer>>`를 가지며, `CLayer`는 `list<shared_ptr<CGameObject>>`를 들고 매 프레임 `Priority_Update → Update → Late_Update`를 구동한다.

### 레벨 전환 흐름

Level 전환 요청은 `CLevelTransitionService`에 제출한다. `CMainApp`은 이전 프레임의 Level update/render가 끝난 뒤 다음 Update 시작에서 `LOADING` 진입과 목표 Level activation을 수행하는 유일한 `Change_Level` 호출자다. 새 Level은 자신의 첫 Update/Late_Update로 렌더 큐를 만든 뒤 Render한다. Loading 진입 시 STATIC의 Lobby 이미지와 캐릭터 선택 창을 숨겨 UI 갱신 억제 중 이전 화면이 남지 않게 한다. `CLevel_Loading`은 Loader와 목표 presentation 준비가 성공한 뒤 activation 요청만 제출한다. 월드에서 캐릭터 선택으로 명시 복귀할 때는 시작되는 운명 배경을 표시하고, 실제 채워진 로스터 슬롯의 모델·생성 외형·장착 아바타를 기존 선택창 준비 경로로 완성한 뒤 Lobby를 활성화한다. 마지막 active local character ID의 슬롯을 다시 선택하며 실패는 저장 슬롯을 보존하고 Loading 재시도를 제공한다. 최초 빈 Lobby의 캐릭터 미리 로드는 계속 생략한다. 로드는 `parse -> validate -> stage -> commit`이며 실패/취소 시 staging을 rollback한다.

`CLevelRegistry` descriptor의 `MAP_LOAD_SCOPE`가 제품 맵 로딩 범위의 런타임 정본이다. Bern과 Valtan 제품 Level은 자신의 진입/전투 범위와 배경만 로드한다. Loader와 `CMapPlacementRuntime`은 같은 `MAP_LOAD_SCOPE`를 소비해야 하며 한쪽만 필터링하면 안 된다. 로더 작업 스레드의 실패는 상태와 HRESULT로 반환하고 `MessageBox`로 대기시키지 않는다.

### 서버 권위 월드 파이프라인

MapTool의 현재 지원 범위인 player spawn/NPC/boss/triggerBox/collisionBox 배치는 `Data/Worlds/<AreaId>/Gameplay.world.json`에 stable placement ID로 저장한다. Valtan monster anchor/wave/group은 같은 Area의 `SpawnGroups.world.json`에 분리하며 triggerBox는 stable group ID만 참조한다. `Tools/WorldPipeline/Publish-WorldGameplay.ps1`이 actor/encounter/shape/spawn 참조와 `MonsterProfiles.json` formatVersion 2의 추적 유지 거리·회전·가속·감속·도착 감속 반경을 검증한 뒤 `Server/Bin/DataFiles/World/*.worldbootstrap`과 spawn-group bootstrap v4를 한 transaction으로 생성하며 데이터 배포 시 이 publisher를 명시 실행한다. 제품 일반 몬스터는 Server에서 타깃 hysteresis, 공격 중 대상/방향 고정, navigation 경로 단축, 제한 회전과 가감속, 기존 원형 body sweep/slide를 사용하고 Client에서 2-tick transform 보간, occurrence 기반 결정적 공격 clip pool, 비공격 중 transient hit clip을 사용한다. presentation clip과 playback rate는 `MonsterCatalog.json` formatVersion 2가 소유하며 Server timing을 바꾸지 않는다. 수업용 `CMonster` 경로는 이 계약에 포함하지 않는다.

Server는 fixed 30 Hz에서 world entity의 transform/action/pattern state를 소유하고 현재 Shared protocol v132 snapshot으로 보낸다. Colosseum 대기열 113~116, 장비 아이템 내구도·수리 117, Waterpang AI 튜닝 118~119, 용병 초대 120, 지속 경기 상태 121, 단일 Guide 시작·종료 122를 유지하고 Colosseum 준비 완료 123·베른 귀환 124를 사용한다. 경기 ID는 모든 요청·상태에서 uint64다. `C2S_ENTER_WORLD`와 `S2C_PLAYER_SPAWNED`의 외형 JSON은 16 KiB 이내의 검증된 class별 customizing preset이며 음성·칭호·장비 아이템 내구도·소지금과 함께 월드 전환에 보존한다. 임의 asset path를 Server authority로 전달하는 계약은 아니다. Debug Next Pattern을 live Product/같은 owner Flow/idle에서 채택하는 typed command와 기존 예약·취소 CAS identity/lifecycle을 유지한다. Complete Play와 Restart는 현재 Server-active gameplay definition revision을 wire에 포함해 exact CAS하며, 다른 protocol version의 Server/Client를 섞어 실행하지 않는다. Client의 `CClientReplication`과 `CValtan`은 표현만 담당한다. UI·MapTool·Client GameObject가 제품 보스 판정을 직접 결정하지 않는다.

Colosseum은 베른 NPC 대기열의 첫 대기자가 시작한 Server 10초 기한에 남아 있는 인간 1~4명을 입장 순서대로 양 팀에 교차 배정한다. 4명이 모여도 기한을 앞당기지 않으며 경기마다 private `CGameRoom`을 소유한다. 맵과 실제 참가자 외형의 준비 완료 후 `RECRUITING`에서 이동·우클릭 용병 초대로 각 팀을 인간+용병 4명으로 채운다. 팀별 다섯 직업 후보를 제공하며 인간이 없는 팀은 Server가 용병 네 명을 자동 선택한다. 양 팀 모집 완료 후 Server clock으로 `ENTRY_COUNTDOWN` 3초의 흰색·노란색 “전투 아레나에 진입합니다.”, `INTRO` 8.6초의 팀당 네 명 도열, 기존 `COUNTDOWN` 10초, `ACTIVE` 120초, `FINISHED` 결과를 진행한다. 선택된 최대8명의 `Participants`와 후보 포함 최대14명의 `Players`를 구분하고 arrival index는 `team + slot * 2`다. 같은 팀은 근접·장판·투사체 피해에서 제외하며 적팀 사망당 1점, 3초 뒤 최초 팀 대기 자리에서 부활한다. 종료 후 typed 귀환 요청이 승인되면 보존한 캐릭터로 베른에 돌아간다. 세부 public 계약은 팀 인터페이스 사용서의 Colosseum 절을 따른다.

Debug의 F1 Level Navigation은 Server 승인 및 복제를 사용하는 unmatched Colosseum 직접 입장을 유지한다. match ID가 없으므로 PvP·점수·결과를 생성하지 않으며 대기열 준비 완료를 기다리지 않는다. Debug Lobby의 `Colosseum Preview`와 F1 결과 미리보기는 동일한 제품 View에 실제 로컬 캐릭터와 예시 점수만 넣는다. 정식 queue match에서는 미리보기가 준비 장벽을 생략할 수 없고 replay/seek도 잠근다.

콜로세움 F1 `Colosseum HUD / Result UI Preview`의 `Play Defeat UI`는 원본 `defeat_mc` 배너를 기존 제품 UI 경로로 재생한다. 정식 경기 결과는 로컬 PlayerId/NetEntityId를 Server 팀과 조인해 승리/패배/무승부를 선택하며 미확인 팀을 패배로 대신 표시하지 않는다. 결과별 원본 프레임 길이를 보존하고 양쪽 Client의 승리 팀 컷신 시작 시각은 동일하게 유지한다.

발탄 World 에테르 구슬은 Area `LV_LUT_HEARTRB_ED.mapeffects.json`의 optional `pickup`이
정본이다. `Tools/MapPipeline/Publish-MapAuthoring.ps1 -AreaId LV_LUT_HEARTRB_ED -Scope Effects
-Mode Publish`가 Client mapeffects와 Server `DataFiles/World/VALTAN_ARENA.worldpickupsbootstrap`을
같은 transaction으로 게시한다. Server domain owner의 `world.pickups`와 Product runtime 존재
검사가 이 파일을 포함하며, Server는 시작할 때 읽는다. World 도구의 에테르 구슬 1~6에서
벽 위 위치·착지 위치·벽 ID를 편집하고 낙하를 Preview할 수 있다. 실제 낙하·획득·전멸 보호는
Server가 판정한다. 게시 후 실행 중 Server는 다시 시작해야 하며 도구 Reload는 별도 동작이다.

Kouku의 `Book1_Monsters`/`Book2_Monsters`와 Valtan의 `Stage_1`/`Stage_2` 웨이브 트리거(각각 `spawn.kouku.book1`/`spawn.kouku.book2`, `spawn.valtan.stage01`/`spawn.valtan.stage03`)는 Release Server에서 지금처럼 밟으면 그룹이 시작된다. Debug Server는 이 네 상자를 밟아도, G를 눌러도 실행하지 않고 안내도 보내지 않으며, F1 `KoukuSaydon Arena`의 `Bingo Board` 아래 `Normal Monster 1/2`와 발탄 아레나 안에서만 보이는 `Valtan Arena`의 같은 이름 버튼이 typed 명령 `C2S_DEBUG_RESUMMON_WAVE_MONSTERS`(현재 protocol 105)를 보낸다. Server는 `CServerTriggerSystem::Find_WaveMonsterButton`의 고정 표로만 (world, button)을 그룹에 연결하고, 그 그룹의 살아 있는 monster를 제거한 뒤 그룹을 초기화해 첫 wave부터 다시 시작한다. monster는 그룹의 저작 anchor에 나타나며 플레이어 위치와 무관하다. 결과 메시지는 없고 monster는 world snapshot으로 온다. Release는 이 명령을 무시한다. `Stage_MiniBoss_Spawn`, `Stage_3`와 다른 월드의 트리거는 Debug에서도 그대로 동작한다. Valtan의 이전 `Stage_Boss`/`Stage_Boss_ArenaEntry`는 비활성이고 최초 레이드 진입은 `Stage_Boss_Assembly`의 Server 10초 집결·자동 입장 경로를 사용한다. Debug/Release 구분은 컴파일 시 `_DEBUG`이고 Server/Client는 같은 protocol 105로 함께 빌드·재시작한다. 통합 wire는 무적 구역 연출 펄스, 웨이브 재소환, WALL_CLIMB, GuardianKnight ember snapshot, 카드비 occurrence scale, 고대의 바다 flight 입력·snapshot과 F1 에스더 지정 소환을 포함하며 이전 peer와 호환되지 않는다.

### 최소 수련장 Area

`dev.training.ground`는 새 Engine Level이 아니라 기존 `LEVEL::DEVELOPMENT`를 사용하는 Debug Map Editor Test 진입이다. 제품 캐릭터 테스트는 `Lobby-approved WORLD_ID::CHARACTER_SELECT_ARENA -> LEVEL::CHARACTER_SELECT -> LV_LOBBY_CLASSSELECT_SL00`을 사용한다. Lobby가 port `7777`의 `S2C_ENTER_ACCEPTED` 전체 payload를 검증한 뒤에만 기존 socket을 one-shot handoff하며 offline Preview와 `Preview / Server Play` 분기는 없다. Character Select는 직접 connect/send하지 않고 queued snapshot을 `CClientReplication`으로 소비해 HUD, 우클릭 이동, class quick-slot 스킬을 Server snapshot으로 반영한다. class thumbnail 선택은 target asset을 admission한 뒤 typed class-change command를 즉시 제출한다. Server는 identity와 살아 있는 위치를 유지하고 새 profile로 전투 상태를 초기화하며, 사망 상태면 원래 spawn을 navigation projection한 위치에서 부활시킨다. Client는 snapshot class 변경을 보고 같은 entity presentation을 transactionally 교체하고 Controller sequence를 보존해 새 class skill을 계속 제출한다. Client host는 process-local `LOSTARK_SERVER_HOST`를 우선하며 값이 없거나 `0.0.0.0`이면 현재 팀 endpoint `192.168.200.139`를 사용한다. 연결 실패·거부·5초 승인 timeout은 Lobby에 남고, 진입 후 disconnect는 Lobby로 복귀하며 자동 local gameplay fallback은 없다. Debug ImGui의 `Monster / Mid Boss (Lugaru) / Valtan` 선택과 `Spawn Selected`는 stable ID만 Server에 보내며, Server가 Character Select의 SpawnGroups 또는 disabled Valtan placement를 검증·활성화한다. Client local spawn은 없고 Valtan presentation asset만 Engine batch prototype commit으로 지연 준비한다. `Show Combat Colliders`는 Server가 복제한 radius의 Debug wire만 토글하며 damage에는 관여하지 않는다. Bern/Valtan map 진입도 마지막 Server 승인 class로 Lobby Server 승인이 필수다.

Server는 `CHARACTER_SELECT_ARENA` 진입 session마다 독립된 `CGameRoom` simulation을 만든다. 따라서 class 변경, 몬스터 소환, collider 판정과 damage는 모두 Server에서 실행되지만 다른 Character Select session과 player/entity/HP/damage snapshot을 공유하지 않는다. session 퇴장 시 queued `LEAVE`를 room tick이 소비하고 private simulation을 폐기한다. `BERN`, `VALTAN_ARENA`, `TRAINING_GROUND`는 world별 shared simulation을 유지한다.

2026-10-03 23:59 KST까지 공유 LAN Server는 `Framework.slnLaunch`의 `Server + Client` profile로 `0.0.0.0:7777`에 수신하고, 같은 팀 LAN의 Client는 `192.168.200.139:7777`에 접속한다. `Tools/Network/TeamLanEndpoint.json`이 endpoint와 만료일 정본이며 모든 에이전트는 pull 후 `Tools/Network/Sync-TeamLanEndpoint.ps1`을 실행해 Git 제외 debugger 설정을 동기화한다. 공유 x64 debugger 설정과 코드 기본값도 같은 endpoint를 사용하며, 실제 `Ctrl+F5` 시작은 사용자가 수행한다. Visual Studio가 이전 값을 캐시하면 project Reload 또는 IDE 재시작이 필요하다. `0.0.0.0`은 Server bind 주소이지 Client 접속 주소가 아니다. 세부 설정, 동일 revision/build/resource 준비와 `10049` 진단은 `.md/TEAM/TEAM_GAMEPLAY_INTERFACE_HANDBOOK.md`의 `서로 다른 장소에서 Server와 Client 연결`을 따른다.

개인 로컬 F5 테스트는 `Sync-TeamLanEndpoint.ps1 -EndpointMode Local`로 명시적으로 선택한다.
Client 접속과 Server bind는 `127.0.0.1:7777`이고 개인 `.vcxproj.user` 선택은 다음 기본 sync에도
보존된다. 팀 기본값으로 돌아가려면 `-EndpointMode Team`을 사용한다. 공유 JSON과 C++ 기본값은
바꾸지 않는다. VS Reload/재시작 후 `Debug / x64`, `Server + Client`를 선택해 F5로 시작한다.
연결 실패 시 자동 fallback이 아니라 사용자가 선택한 실제 로컬 Server를 사용하는 경로다.

Lobby fallback은 Client의 first-terminal reason과 semantic recovery를 실행 파일 옆 process별 JSONL에
보존하고 Lobby에 표시한다. direct LAN의 한 connection은 Client `localEndpoint`와 Server
`peerAddress:peerPort`로 대조하며 Server도 session close reason, world/player, packet/error와 outbound
지표를 JSONL/stdout에 기록한다. Server room의 LEAVE는 일반 ingress cap과 분리된 deduplicated priority
cleanup으로 처리해 queue 포화와 close/entry race가 player slot을 남기지 않게 한다. capture 위치와 4인
`ROOM_FULL` 판정 절차는 팀 handbook의 `Lobby fallback 진단과 4인 대조`를 따른다.

- visual admission: `LV_DEV_TRAINING_GROUND.mapassets`의 RCArena 10종만 로드
- visual placement: authoring 18개를 publisher가 runtime placement로 승격
- gameplay: 클래스 중립 `playerSpawn` 4개만 저장하며 `archetypeId`는 `null`
- navigation: `Data/Navigation/LV_DEV_TRAINING_GROUND.navgrid.json`에서 32×32 runtime grid를 결정적으로 생성
- runtime: `CClientReplication -> CPlayerController -> IPlayerCommandSink`와 `CCombatHUDViewModel`을 사용
- 선택 진단: 사용자가 요청하면 `NetworkProtocolHarness`, `Server.exe --contract-test` 또는 관련 domain 검사를 실행할 수 있다.
- runtime validation: `Framework.slnLaunch`로 실제 Server와 Client를 함께 실행해 Lobby → Server 승인 Character Select 진입, class 연속 변경과 각 class 스킬 snapshot, 우클릭 이동, F6 follow/free와 free-camera command 차단, disconnect 시 Lobby 복귀, Bern/Valtan 진입을 확인

`playerSpawn`은 자리와 transform만 소유한다. 실제 character class는 Lobby/session 선택과 `C2S_ENTER_WORLD`가 소유하며 MapTool/world JSON이 특정 클래스를 고정하지 않는다.

Lobby에는 Lance Master, Gunslinger, Slayer, Artist, DimensionMaster, Warlord 여섯 slot이 보이며 여섯 class 모두 Client Loader/Spec과 Server player profile까지 연결되어 Bern/Valtan/Training 입장 계약을 사용한다. 실제 runtime payload는 팀장이 관리하는 `Client/Bin/Resources` 물리 폴더를 사용한다. DimensionMaster는 combined body `.wmodel`과 `WP_WSWP_M_06` L/S/P/E 네 정적 기본 무기 파츠를 사용하고, Warlord는 body가 얼굴과 눈만 그려 머리카락이 별도 equipment 파츠이고 총창과 방패 두 무기를 함께 든다. 나머지 네 class는 body/equipment/weapon 형식이다. 여섯 class의 quick slot과 LMB 평타는 `Data/Balance/PlayerSkills.json`의 Server 계약으로 연결된다. ACTIVE 슬롯은 Lance Master `Q W E R A S T V ALT_V`, Gunslinger `Q W E R A S D F T V ALT_V`, Slayer `Q W E R A S D F V ALT_V`, Artist `Q W E R A S T V Z ALT_V`, DimensionMaster `Q W E R A S D F T V ALT_V`, Warlord `Q W E R A S D F T X V ALT_V`다. Artist는 `Z` 저무는 달을 사용하고, Warlord는 `X` 전장의 방패와 `Z` 방어 태세 전환을 사용한다. LMB COMBO skillId는 각각 `34010/38000/45000/31000/2050010/17000`이다. 입력과 HUD는 실제 class 정의만 노출하고 누락 class를 Lance Master로 대체하지 않는다. 제품 Character presentation은 `Data/Animation/Authored/<Asset>/<Asset>.skillbindings.json`의 skillId → ordered model clips를 사용한다. `Data/Animation/Reference`의 clip/notify/chain/timing 문서와 `.skilltiming/.clipmap/.animnotify/.clipseq`는 저작 참고용 read-only이며 runtime 정본이 아니다.

탈것은 `Data/Actors/VehicleCatalog.json`(Client 표현: 모델·좌석 본·탈것 idle/run·직업별 탑승자 클립·원작 재질)과 `Data/Vehicles/VehicleProfiles.json`(Server 이동 속도, `EFTable_Vehicle.MoveSpeed` cm/s ÷ 100)이 정본이다. `Tools/GameplayPipeline/Publish-VehicleProfiles.ps1 -Mode Publish`가 `Server/Bin/DataFiles/Vehicles/Vehicles.bootstrap`을 만들고 `CGameRoom`은 이 파일 없이 준비되지 않는다(`Invoke-BuildDomainOwner.ps1 -Owner Server`의 `vehicles.profiles`). H 키가 protocol 82의 `C2S_SET_VEHICLE_RIDING`으로 탑승/하차를 요청하고, Server는 Bern·Character Select에서만 허용하며 사망·강제 행동·광대·마리오·패턴 속박 등에서는 매 tick 강제 하차시킨다. 탑승 중 캐릭터 스킬·에스더 요청은 거부되고 다른 월드 입장은 도보로 시작한다. 탑승 중 R은 하차, Space/Q/W/E는 `EFTable_Vehicle.MovingSkill/SkillId0~2`의 탈것 스킬을 기존 `C2S_USE_SKILL`로 요청한다. 스킬 정의(slot·`EFTable_Skill.Cooltime`·행동 길이·PSA `b_root` 루트 이동 샘플)는 `Tools/VehiclePipeline/build_vehicle_skills.py`가 `VehicleProfiles.json`/`VehicleCatalog.json` formatVersion 2에 기록하고 bootstrap v2의 `VEHICLESKILL` 행으로 publish한다. 베른 배 9종(8200~8208)은 탑승 중 Space로 원작 쾌속 운항을 요청한다. `VehicleProfiles.json`의 optional `boost` 블록이 `EFTable_VoyageShip` level 1의 `MoveSpeed + BoostSpeed`를 같은 divisor로 나눈 속도를 소유하고, 지속 시간과 쿨타임은 같은 배의 SPACE `VEHICLESKILL` 행(`BoostSkillId` → `EFTable_Skill.Cooltime`)이 소유한다. publisher가 bootstrap v4의 `VEHICLE` 11번째 필드로 싣고 Server `Resolve_PlayerMoveSpeed`가 부스트 tick 동안 그 속도를 돌려준다. 배 9종만 optional `projectTuning`을 가지며 현재 저장값은 `moveSpeedMultiplier` 2, `boostSpeedMultiplierOfMoveSpeed` 3이다. 원본 `source`와 `boost` 값은 그대로 두고 publisher가 게시 속도만 `MoveSpeed × moveSpeedMultiplier`로, 부스트를 그 게시 속도의 `boostSpeedMultiplierOfMoveSpeed`배로 계산하므로 현재 게시값은 3.6~4.4 m/s와 10.8~13.2 m/s다. 두 배수는 각각 1~10이고 8200~8208 밖이거나 `boost`가 없으면 거부하며, 게시 결과가 30 m/s를 넘거나 부스트가 평속 이하면 실패한다. bootstrap 세대는 4 그대로이므로 게시본과 Server 재시작만 필요하고 protocol과 Client는 바뀌지 않는다. 일반 탈것 스킬과 달리 `VEHICLE_SKILL` 상태로 들어가거나 이동 목표·경로를 지우지 않으므로 클릭 이동 항해가 끊기지 않고, 다시 눌러도 창이 갱신될 뿐 배수가 중첩되지 않는다. 복제는 기존 `SNAPSHOT_PLAYER.fMoveSpeed`를 쓰므로 protocol 변경은 없고 bootstrap 세대만 3 → 4로 올라가니 Server 실행 파일과 게시본을 함께 갱신한다. 기존 v3 게시본은 계속 읽히고 부스트 없는 탈것의 11번째 필드는 0이다. 원작의 쾌속 게이지(`BoostGauge` 500 용량, `GaugePerUU` 거리 회복, 1회 500 소모)는 구현하지 않았으므로 현재 제한은 쿨타임뿐이다. 하차와 강제 하차는 부스트를 즉시 끝낸다. Server는 protocol 85 `PLAYER_ACTION_STATE::VEHICLE_SKILL`로 쿨타임·이동 잠금·루트 이동(navigation clamp·collision)을 소유하고, Client는 action age로 탑승자·탈것 클립 체인을 seek한다. 파티클·사운드·버프·HUD는 없다. Client `CCharacter`는 snapshot의 `iVehicleId`로 `CPart_Vehicle`을 붙이고 좌석 본(`b_cockpit`) 위치를 표현 루트에만 더하며, 창술사·워로드·도화가·차원술사는 `Character/<Class>/AnimSets/<Class>_RideHorseAnimSet.wmodel`의 `ride_horse_*` 클립을 사용한다. 황금 테르페이온(6705) 몸체는 SourceCharacter program 85, 장식은 24, 갈기는 18이다. 고요한 별빛의 가호(9370, 몸체 86·반투명 외피 88), 레인보우 모코보드(7209, 87), 아우프슈텐-R(8302, 85), 바다 유니콘 튜브(8906, 24), 고대의 신화(9524, 89)가 추가돼 6종이며 직업별 `…_Ride{Horse,Swing,Hoverboard,HeavywalkerBm9,Tube,Dragon2}AnimSet.wmodel`을 쓴다. 은색 전투 랩터(7104)는 외형 문제로 제외했다. SourceCharacter program을 새로 설치할 때 CSO 변형 그룹 경계(`Engine/Private/Shader.cpp`, `Tools/EffectPipeline/native_shader_dispatch.py`, 현재 마지막 그룹 84~89)와 `Model.cpp` 상한을 함께 늘린다. 탑승 자세는 `EFTable_Vehicle.RidingMode`를 원본 `ActionConditionRidingModeOutput` enum 순서로 읽는다. 탈것 파츠의 반투명 원작 재질(program 18 양면·88 단면)은 BLEND 그룹에서 forward로 그린다. H가 탈 탈것은 Debug F1 `Vehicle Riding (Debug)`에서 고르며, 선택이 없거나 직업 탑승 자세가 없으면 catalog 첫 탈것을 쓴다. Debug는 Bern·Character Select Loader에서 탈것 모델을 미리 읽지 않고, Server snapshot의 첫 탑승 ID에 대해 기존 `CVehiclePresentationAssetService`로 필요한 모델·재질만 동기 준비한다. 같은 Level의 재탑승은 prototype을 재사용하고 Level 재진입 시 캐시를 초기화한다. 최초 탑승은 모델 로딩 시간을 부담하며 탑승자 animation set은 기존 캐릭터 bundle에 유지한다. Release는 기존 진입 선로딩을 유지한다.

Area Loader는 여섯 class binary를 전부 선로드하지 않는다. `CPlayableCharacterAssetService`가 선택 class를 먼저 admission하고 `CClientReplication`이 다른 class의 최초 spawn을 받을 때 같은 경로로 한 번만 추가한다. 이 경계를 우회하는 두 번째 model loader나 silent fallback을 만들지 않는다.

### DimensionMaster Guide와 안내 저작

기존 Guide AI Tool을 확장한 창이다. Debug F1 → `DimensionMaster Guide`, 또는
World Level Tool → `DimensionMaster Guide`에서 같은 창을 연다. 별도 AI 통합 창을
중복 생성하지 않는다. 기본 창960×860에서 대사·콜라이더·트리거·콤보와 기존 Combat Detail을 편집한다.

Bern의 단일 가이드를 우클릭해 `가이드 - 차원술사 안내 시작`을 선택한다. 다른 사용자가
안내 중이면 `다른 플레이어 안내 중`을 비활성으로 표시한다. owner는 같은 메뉴의 `안내 종료`를 사용할 수 있다.
안내 시작은 서버와 같은 XZ거리10m 안에서 허용하며, 멀리서는 `가까이 가서 시작`을 표시한다.
안내 종료에는 이 거리 제한을 적용하지 않는다.
시작 시 새 actor·파티 생성은 없으며 `IPlayerCommandSink::Request_GuideControl`이 protocol132의 `C2S_GUIDE_CONTROL(122)` START/STOP을 보낸다. 서버가 안내 상태를 확정하고 인사·지역 대사는 owner의 채팅과 머리 위 말풍선으로 표시한다.
배 승선 또는 레이드/PvP/섬 이동 시 같은 가이드는 마지막 Bern 위치에서 기다린다.
Bern 복귀가 서버에서 commit되면 다시 걸어와 안내한다. 종료·접속 해제 뒤에는 옛 귀환
신호가 안내를 되살리지 않는다. 기존 용 탑승·비행 추종은 유지한다. 보스 레이드 동행은 폐기했다.

정본은 `Data/Guide/GuideCatalog.json`과 `DimensionMaster/{Placement,Prompts,Triggers,Combat}.json`이다.
Guide ID → Trigger/Box ID → Prompt ID → Text segments를 연결한다. Bern category의
SPACE_ENTER는 플레이어의 진입을 감지한다. `콜라이더` 탭에서 박스 행을 선택하면 별도
`Collider Detail` 창이 열린다. Position은 월드 중심, Size는 전체 X/Y/Z 크기(m), Rotation은
Y축 degree이며 기존 halfExtents로 저장한다. 상세 창에서도 Save/Publish를 실행한다.
위치 Picking은 맵을 한 번 클릭해 중심을 지정하고 ESC·우클릭·선택 변경 시 기존 위치를 보존한다.
`Show Debug`와 `All colliders in active Area`는 현재 지역의 모든 Guide 박스를 표시한다.
선택은 노랑, 다른 활성 박스는 청록, 비활성은 회색이며 box ID를 함께 표시한다.
표시는 편집 중 draft이고 실행 중 Server의 적용 증거가 아니다. 탭 전환·창 접힘에도 표시를 유지한다.
수리 NPC2곳, 항구 NPC3곳, 레이드 NPC2곳(베다·아일라라), 제련·물·아바타 상인·
물약 상인·PvP 입장 NPC의 박스와 귀환 문구가 준비되어 있다. 시작 인사는 GUIDE_STARTED,
상점 안내는 해당 NPC의 SPACE_ENTER로 연결한다. 안내 시작·월드 귀환 시 이미 안에 있는
박스는 새 진입으로 세지 않는다. Guide만 재배치될 때는 owner 접촉 기록을 유지하고,
owner가 스퀘어홀 등으로 새 박스에 실제 진입하면 안내한다. 예약 후 박스를 떠난
미시작 공간 대사는 보내지 않는다.
NPC anchor는 위치·회전을 복사한 참조다. NPC를 옮겼으면 Guide를 Load한 뒤 다시 복사한다.
삭제·비활성·비NPC anchor, 복사 좌표·회전 불일치와 대사·콤보가 모두 빈 활성 trigger는
편집용 Validate에서 경고하고 Save/Publish/CheckPublished에서 거부한다.

Save는 원본만 변경하고 Publish는 `Tools/GuidePipeline/Publish-Guide.ps1 -Mode Publish`로
Client/Server `Bin/DataFiles/Guide/Guide.runtime.json`만 교체한다. `-Mode Validate`와
`-Mode CheckPublished`로 검증한다. 실행 중 Server는 시작 때 읽은 revision을 유지하므로
파일 게시와 재시작 후 적용은 구분한다. 도구가 Client/Server 종료나 Reload를 강제하지 않는다.
현재 protocol132의 Server/Client를 함께 빌드한다.

### 바이너리 에셋 파이프라인

런타임 모델 입구는 `CModel` 하나로 통합한다. `CModel::Create()`는 FBX를 Assimp로 읽고, `.wmodel`은 `CWModelDecoder`로 읽은 뒤 모두 기존 `CMesh / CMaterial / CBone / CAnimation`으로 변환한다.

- `CCookedModel`과 `CBinaryAssetObject` 경로는 제거됐다. 동등한 두 번째 런타임 모델 경로를 다시 만들지 않는다.
- `Engine/Public/BinaryAsset/`의 `CBinaryReader`, `IModelDecoder`, `CWModelDecoder` 등 decode 기반 코드는 `CModel` 내부의 `.wmodel` 입력을 지원한다.
- WModel 1.2는 정적 UV1, 1.3은 skinned extra UV, 1.4는 정적 UV1과 선택적 UV2를 보존하며 기존 1.0~1.3도 읽는다. 1.4는 실제 UV2가 있는 정적 자산에만 사용하고 metadata evidence bit 17과 채널·stride·finite 값을 함께 검사한다. 기존 자산을 일괄 재변환하지 않는다. 런타임 `VTXMESH`는 UV2를 끝에 둔 76-byte 구조이며 기존 채널 offset은 유지한다. map material의 baked lighting에는 실제 UV1이 필요하고, source material의 `requiredExtraUVMask` bit 0/1은 각각 UV1/UV2가 없는 모델을 로드 전에 거부한다. 재질·배치별 lightmap 입력 계약은 `.md/TEAM/AREA_DATA_LAYER_GUIDE.md`의 선택적 map material 절을 따른다.
- WModel 1.5는 원본 skinned NORMAL/TANGENT 복구 자산 전용이며 기존 76-byte 정점 뒤에 ±1 tangent handedness를 더한 80-byte 저장 형식이다. 기존 `CModel` decoder가 nonzero finite N/T/cross와 부호를 검사하며 GPU 정점 구조는 바꾸지 않는다. 1.5에 extra UV/COLOR0를 혼합하지 않는다. `Tools/ModelAssetConverter/restore_skinned_source_basis.py`는 원본 glTF와 설치 1.0 모델의 모든 삼각형 위치·UV를 확인한 후보만 출력하며 골격·클립·재질을 보존한다. 기존 1.0~1.4 자산은 계속 같은 계약으로 읽는다.
- 신규 맵·캐릭터·보스 모델은 `CLoader -> CModel Prototype -> GameObject의 CModel Component` 계약을 사용한다.
- `.wmodel` 머티리얼에 diffuse와 emissive가 모두 없으면 `CMaterial`이 1×1 회색 diffuse를 만들어 형상 확인을 보장한다. 이는 안전망일 뿐이며 최종 에셋은 실제 텍스처 경로를 가져야 한다.
- 추출·스케일·텍스처 복구의 상세 주의사항은 `.md/GB/07-29/gotchas.md`를 따른다.

### 런타임 에셋 루트

`CRuntimeAssetRoot::Get()`이 평탄화된 런타임 Resources 루트를 해석한다.

1. 환경 변수 `LOSTARK_RESOURCE_ROOT`가 있으면 그 경로
2. `LOSTARK_SHARED_ASSET_ROOT`가 있으면 그 경로 자체. 구형 `.../LostArk` 래퍼를 자동 보정하지 않는다.
3. 없으면 `<exe 폴더>/Resources` 또는 그 부모의 `Resources`

팀원마다 팩 위치가 다를 수 있으므로 **경로를 코드에 하드코딩하지 말고 `CRuntimeAssetRoot::Resolve()`를 쓴다.** asset ID는 Resources 상대 경로이며 절대 경로와 `..` 탈출은 거부한다.

### 디버그 툴 (ImGui / MapTool)

`CMainApp`이 Developer Tools 허브를 소유하고 Debug/Release에서 F1로 토글한다. Release도 F7로 Profiler 창을 열어 Capture 수집과 이름 있는 JSON 저장을 사용할 수 있으며 노란 FPS는 cinematic HUD 숨김 외에는 항상 표시한다. Debug 허브는 Level Navigation(Lobby, Character Select, Bern, Valtan, KoukuSaydon, Entrance PvP Arena, Maharaka), Balance Test, Profiler, 광기·체력바 위치 조절과 저장·재로드, Valtan/Kouku Boss Tool과 아레나 Load/Complete Play/Kill Boss, Valtan 벽·지형 상태 선택을 제공하며 기본은 닫힘이다. F6는 gameplay camera의 follow/free mode를 전환한다. Free camera는 WASD 이동, Tab mouse-look 전환을 사용하며 그동안 `CPlayerController`는 물리 key/mouse edge만 동기화하고 gameplay command는 제출하지 않는다. follow 복귀 뒤 새 press부터 제출한다. F7은 Debug/Release에서 Profiler 창만 열고 닫는다. Capture 수집은 창 안에서 켜고 끄며 창을 숨겨도 계속된다. F2~F5와 F8~F12를 레벨/도구 전환에 사용하지 않는다. ImGui가 입력을 가져갈 때는 `CGameInstance::SetInputBlocked()`로 DirectInput 폴링을 막되 Character Select Server gameplay는 text input이 아닐 때만 명시적 keyboard passthrough를 사용한다. Client 실행 인자와 `CMainApp` 내부 runtime harness를 검증 경로로 다시 만들지 않는다.
베른·발탄·쿠크 자유 카메라의 기본 속도는 20m/s다. Debug F1 `Camera`에서
0.1~400m/s로 조절한다. Debug 발탄·쿠크는 같은 아레나의 process-session 값을 유지하고,
베른과 Release 조절값은 현재 맵 방문 동안 적용한다. Shift는 현재 속도의 30배다.
Debug/Release Bern의 F1 → `Bern Entrance Camera`에서 `Start Bern Cutscene`으로 입장 컷신을
반복 재생한다. 기존 경로·FOV·시간을 사용하며 종료 또는 ESC 뒤 시작 전 follow/free 상태로
돌아간다. 컷신 재생 속도는 자유 이동 속도와 별개다. 재생·편집·전환 충돌이나 준비 실패는
기존 상태를 유지하고 버튼 아래에 이유를 표시한다. F7 Capture를 먼저 켜고 재생하면 같은
경로를 반복 측정할 수 있다. 최초 입장의 자동 재생 여부나 정본 카메라 JSON은 바꾸지 않는다.
Debug F1 `Dragon`은 고대의 바다 탑승·하차, 비행 카메라 거리·pitch·주시 높이·방향 추종,
지상·비행·상하 속도를 조절한다. 지상 탑승은 기존 캐릭터 시점을 유지하며 E로 이륙한 뒤에만
비행 카메라를 적용한다. 속도 Save는 `Data/Vehicles/VehicleProfiles.json`의 해당 필드만 저장하고,
Save + Publish는 `Server/Bin/DataFiles/Vehicles/Vehicles.bootstrap`도 갱신한다. 이동 수치는 Server 재시작 후 적용된다.
고대의 바다는 지상10m/s(원본 moveSpeed5와 프로젝트 override10), 비행16m/s, 상하8m/s다.
비행 중 Server는 실제 고도의 충돌을 검사하며 걷기 nav 밖 이동을 허용한다. 착륙은 현재 XZ의
walkable 지면과 충돌 검사를 요구하고, 실패하면 비행을 유지한다. 강제 하차는 마지막 안전 지면으로 복귀한다.
F6 자유 카메라에서 `Move Player`를 누르면 mouse-look을 끄고 지면 한 번 선택을 대기한다.
Esc/우클릭/follow 복귀는 미제출 선택을 취소하고 Tab으로 mouse-look을 다시 켠다.
이 명시적 Debug 저작 명령은 Server의 navigation 높이·walkability·collision 검증과 typed 응답을 거치며
일반 gameplay 입력을 다시 활성화하지 않는다. Server/Client는 같은 protocol로 빌드·재시작해야 한다.
F1의 `Map Camera / Player` 바로 아래 `Show Navigation`은 현재 제품 Level의 게시 navgrid를
읽는 Debug 오버레이다. 녹색은 이동 가능, 주황은 바닥이 있는 막힌 셀, 자홍은 베이크에서 바닥을
찾지 못한 셀이다. 원본/paint와 게시본이 다르면 막힘 원인을 추정하지 않고 빨간색으로 표시한다.
`Reload Navigation`으로 디스크 표시본을 다시 읽고 `Camera range (m)`로 표시 범위를 조절한다.
셀은 반투명 채움과 2px 외곽선으로 main viewport background에 직접 그리므로 imgui.ini가 암시적
Debug 창을 별도 viewport에 고정해도 사라지지 않는다. 패널은 frustum 밖 셀 수, 카메라 위치,
처음 그린 셀의 world/screen 좌표를 한 프레임 지연된 진단으로 함께 표시한다.
F1을 닫아도 표시되며 Level 전환 시 꺼진다. 실제 Server 메모리·동적 blocker 상태나 베이크를
변경하지 않는다. Development의 Map Editor는 기존 MapTool Navigation 표시를 사용한다.
Client 메인 루프는 대기 중 Windows 메시지를 처리한 뒤 실제 frame delta로 Update/Render를 실행하며,
60fps 소프트웨어 제한을 두지 않는다. `Timer_60`은 기존 UI 소비자를 위한 이름만 유지한 frame clock이다.
Server fixed tick은 Client FPS와 독립이며, Profiler CPU frame time과 실제 프레임 간격은 구분한다.
F1 허브의 Diagnostics는 profiler 활성화와 무관하게 smoothed FPS와 최근 frame time을 항상 표시하며,
Profiler 체크박스는 별도의 CPU/GPU 상세 overlay와 capture를 활성화한다.
Debug의 F1 → `Open Composition Profiler`와 Debug/Release의 F7은 같은 Engine profiler의 CPU 구간, GPU pass, 작업량과 긴 작업을
보여준다. 한국어 `프레임 Profiler`에서 `수집 (Capture)`으로 계측하고 `JSON 저장`으로 `Client/Bin/ProfilerCaptures`에 v3 캡처를 비동기
저장한다. `저장 이름`은 한글을 포함한 선택 이름이며 같은 이름으로 다시 저장해도 timestamp/frame/process/sequence가 다른 새 파일을 만든다.
베른 저폴리 대체는 프레임별 `mapLowGeometry*` 카운터로 컷신 활성 상태, 준비 보유량,
정책·거리·화면 크기 탈락, 최종 선택, 실제 draw/index와 원본 fallback을 구분한다.
반복 조회되는 선택 카운터는 같은 batch의 마지막 판정으로 치환하며 draw 카운터만 실제 제출마다 더한다.
JSON의 `lowGeometryPreparation`은 저장 당시 현재 Level의 준비 결과와 제한된 오류 목록이다.
이 메타데이터를 과거 모든 프레임의 성공으로 해석하지 않으며, 누락된 이전 캡처는 미계측으로 취급한다.
`한 프레임 해석`은 CPU 계측 합집합과 구간 밖 비용, 이전 CPU 처리와 프레임 사이 대기를 구분한다.
`CPU 병목`은 메인 스레드 자체 비용 내림차순이 기본이고, `GPU 패스·draw`는 자체/전체 시간·P95와
같은 유효 GPU 프레임의 draw·메시·인덱스·IA/VS/PS 작업량을 표시한다. 패스 draw는 하위 구간을 포함하며
Engine 계측 경로만 센다. ImGui draw는 별도이고 DirectXTK 내부 draw는 미계측이다. 고유 CMesh는
scene object나 고유 asset 수가 아니다. 조명 수광체·그림자·합성 비용은 정확한 ALU 연산 횟수와 구분한다.
CPU/GPU와 중첩 부모/자식 시간을 더하지 않으며 지연 GPU 결과에는 원래 frame 번호를 표시한다.
`프레임 비교`에서는 선택 완료 프레임과 바로 앞 프레임의 비용·작업량 증감을,
`기준 A/B`에서는 이름 붙인 수집창 또는 검증해 불러온 JSON을 비교한다. 쿠크2관문·빙고 등
다른 장면은 구조 비교이며 동일조건 최적화 수치로 단정하지 않는다. 표시된 context는 수집/저장
시점의 관측값이므로 과거 모든 프레임의 조건 일치를 보장하지 않는다. 예전 JSON의 누락 필드는 미계측이다.
상세 모드에서는 실제 CMesh draw의 패스·이름·재질 슬롯·정점·인덱스·인스턴스를 프레임당
최대512개 기록하고 초과 수를 표시한다. 이름은 asset ID가 아니며 개별 draw GPU 시간은 없다.
`타임라인`은 최근 완료 프레임을 고정해 CPU thread/depth와 GPU pass를 확대·이동한다. CPU QPC와
GPU timestamp의 원점은 별개이며 lane 사이 수평 정렬로 CPU/GPU 실행 인과를 단정하지 않는다.
`메모리`는 Capture 중 최대1Hz로 process private commit/working set, system commit/limit/available,
현재 adapter node0의 DXGI local/nonlocal usage/budget을 표시한다. API 실패는 N/A이며 0과 다르다.
샘플 frame·age·유효성을 표시하고 같은 샘플을 매 프레임 평균에 중복 반영하지 않는다. OS peak는
process lifetime 값이며 현재 캡처 peak가 아니다. allocation stack·자원 residency 추적은 제공하지 않는다.
`상용 엔진과 비교`에서 Unreal의 시간축·task/RHI·RDG·메모리·셰이더·GI 등 개념과 현재 빠진 기반,
관측 수치의 한계 및 다음 실험을 확인한다. 병목 후보는 원인 확정이 아니라 확인할 실험을 제안한다.
F7의 `Bern parallel visibility preparation`은 정적 맵의 CPU 가시성·payload 준비를 큰 작업 묶음으로 분산하는 세션 제어다. Debug/Release 기본은 OFF이며 OFF에서는 Layer의 job 수집도 생략한다. 실제 Bern CPU fixture에서 worker의 안정적인 순이득이 입증되지 않아 명시적인 비교용으로 제공한다. 같은 카메라 cachehit는 준비 작업을 만들지 않고, 작은 작업은 caller에서 처리한다. worker의 CPU 결과를 join한 뒤 기존 소유 스레드가 GPU 업로드·제출한다. CPU 작업 풀은 기존 파티클 경로와 공유하며 파티클은 기존 최대1helper 조건을 유지한다. GPU command list와 fiber scheduler는 이 기능에 포함되지 않는다.
F7의 `컬링 비용·제외량` 탭은 Bern CPU occlusion·거리 정책과 `Bern GPU visibility / indirect`, `Bern GPU HiZ (현재 프레임)`을 세션에서 비교한다. 네 기능은 기본 ON이며 rendering options JSON에 저장하지 않는다. 작은 소품의 거리35/45/60m와 실효 지름 clamp(기준48px/거리 배율,4,128)를 함께 검사한다. 반경3m 초과 정적 구조물은 거리120m×배율 및 고정2px 조건을 함께 만족해야 숨긴다. 초기 숨김은 거리1.1배/지름0.9배 여유를 둔다. 지형·물·반투명·검증되지 않은 wind 변형은 새 거리 제거에서 보존한다. 호환 GPU cohort는 상주 instance를 compute에서 판정·압축해 indirect로 제출하고 현재 프레임의 신뢰 가능한 불투명 원본 depth로만 HiZ를 만든다. GPU 색상 제출은 화면 밖 그림자 전용 후보를 제외한다. 현재 제출 cell의 개별 원본 draw보다 GPU bin 명령이 줄지 않으면 같은 프레임에 CPU 가시성을 준비해 기존 인접 병합으로 복귀한다. HiZ의 source 기준은 현재 active 수이며 GPU-ready callback은 CPU 가림에서 제외한다. GPU 밖 CPU 배치의 기존 가림은 유지하므로 서로 다른 대상의 HiZ와 CPU MOC 비용이 함께 발생할 수 있다. GPU 준비 실패는 CPU 경로로 복귀한다. GPU survivor 수는 CPU 카운터에 추정하지 않는다. Capture에는 설정을, CPU/GPU scope에는 실제 준비·제출 시간을 남기며 최종 FPS는 같은 컷신에서 비교한다.
정적 가림 패스의 실행 정책은 Client가 현재 Level을 기준으로 매 프레임 전달한다. Bern에서만 후보 순회·래스터·검사를 허용하고 Character Select·직업 무비 등 다른 Level은 패스 호출부터 건너뛴다. Engine에는 Client Level enum을 넣지 않으며 세션 OcclusionEnabled 선택과 A/B 원복 값은 바꾸지 않는다.
F7의 `컬링 비용·제외량`은 분석 범위의 CPU 전체/자체 ms·호출 평균과 최근 CPU 완료 프레임의 후보·제외·캐시·draw/index 수를 분리해 표시한다. 부모/자식과 worker 시간을 더하지 않으며 미관측은0ms 측정으로 표시하지 않는다. 같은 창의 프레임 변화·기준 A/B로 비교하고, 전원·장면·카메라·해상도·상세 모드를 맞춘다.
Debug/Release의 F1 → `Bern Entrance Camera`에서 `Start Bern Cutscene`으로 현재 베른의 입장 컷신을 다시 재생한다. 같은 패널에서 베른 입장 컷신 FOV를20~60°로 조절하거나30/35/40/45°를 선택한다. `Use authored FOV`는 세션 override를 지운다. 조절은 다음 카메라 sample부터 적용되며 EXE 실행 동안 유지되고 JSON에는 저장하지 않는다. 일반 이동·선박·다른 컷신 카메라는 변경하지 않는다. 정본 `Data/Encounters/Bern/BernEntranceCamera.json`의16키 기본 FOV는45°이며 직접 로드한다. 이미 메모리에 들어온 cue는 자동 재로드하지 않는다.

F7의 `컷신 재생 + 거리 기록`은 Debug/Release에서 같은 베른 입장 컷신을 요청한다.
이미 진행 중이면 `진행 중 컷신 거리 기록`으로 현재 위치부터 시작하며 그 사실을 저장한다.
기본 100ms와 중심 거리0~250m를 UI에서 조절한다. 고정 예약 tick마다 실제 render 프레임을
하나만 관측하고 지연된 tick 수를 남긴다. cue 시간은 실제 Level clock에서 읽으며 보간하지 않는다.
창을 닫아도 기록하고 컷신 종료·사용자 중단·Level 변경·상한 도달 뒤 기존 exporter로
`Client/Bin/ProfilerCaptures/*bern-distance*.json`에 자동 저장한다. 이름이 없으면 bern-distance를 쓴다.
일반 `JSON 저장`도 보관된 거리 표본이 있으면 같은 파일에 포함한다. 기록 중 누르면 기록을
종료하고 GPU 결과 회수 뒤 일반 raw history와 함께 저장한다. 기록이 없으면 일반 저장을
유지하며 `거리 기록 없음`을 표시한다. 보관 거리 표본과 현재 raw history·저장 시점 metadata는
서로 다른 시간 범위일 수 있으므로 geometry frame과 cue를 기준으로 분석한다.
저장 시작과 실제 디스크 저장 완료를 구분해서 표시한다. 준비·쓰기 실패 때 표본은 현재
실행 중에 유지되며 `JSON 저장`/`컷신 JSON 다시 저장`으로 재시도한다. 앱 종료 시 진행 중인
writer는 기존 취소 정책을 따르므로 완료 경로가 표시된 파일을 확인한다.
일반 raw history1200개와 독립된 `bernCutsceneGeometry` 표본은 최대120초/1200개/200만 source행이며,
표본당 source/draw각2만개 손실, 건너뛴 tick, GPU pending과 종료 사유를 명시한다.
거리는 submesh 표면 최단거리가 아닌 placement/model bounding sphere 중심 거리와 sphere 근접 거리(m)다.
stable placementId+assetId+meshIndex의 이전 실제 표본과 거리 차이·m/s를 기록한다.
거리 범위는 source 목록만 제한하고 mapDraws는 전체 정적 맵 색상 draw다. fallback 개수는 별도다.
CPU 병합/native HLOD/간접 draw를 성공한 제출 경계에서 수집하며 GPU args는
geometry frame+buffer ordinal+offset이 같은 비동기 결과만 결합한다. GPU source의 개별 생존/LOD는
이 readback으로 알 수 없으므로 후보 거리와 cohort/bin 실제 합계를 구분한다.
카메라·가시성·LOD·HLOD 선택과 렌더링 옵션은 계측을 위해 바꾸지 않는다.

노란 FPS 오른쪽의 `Vtx(VS)`는 완료된 전체 GPU 프레임의 vertex shader 실행 수(TK/UI 포함),
`Idx`는 계측된 Engine indexed draw의 인스턴스 포함 참조 수(TK/ImGui 내부 draw 제외)다.
버퍼 정점 용량·고유 정점 수·최종 보이는 픽셀 수가 아니며 `GPU -NF`로 완료 지연을 표시한다.
F7 Capture OFF에도 갱신하고 query/readback 미완료·실패는 `--`로 표시한다. GPU flush/동기 대기는 없다.
기존 cinematic HUD 숨김을 유지하되 사용자가 시작한 컷신 거리 기록 동안만 이 진단 줄을 표시한다.

F7은 창만 열고 닫으며 수집은 창의 Capture에서 명시적으로 시작한다. 창을 닫아도 이미 시작한 수집은 계속된다. Capture/Reset과 상세 CPU 모드는 다음 프레임 경계에서 반영한다.
Release는 좌측 상단에 기존 노란 `FPS N`을 항상 표시하며 저장된 표시 모드를 변경하거나 요구하지 않는다. Debug는 기존 표시 모드를 유지하고 두 구성 모두 cinematic HUD 숨김을 따른다. 명시적인 컷신 거리 기록 동안은 FPS/geometry 진단 줄만 예외로 표시한다. Map/Animation/Effect/Sequence 저작 창은 Debug 전용이고 Release의 docking/외부 viewport는 비활성이다. F1 테스트 허브는 Debug/Release에서 명시적으로 열 때만 표시한다. Release에는 기존 Level Navigation·Balance·Boss 등 공통 도구만 노출하고 Profiler 버튼은 표시하지 않는다.
기본은 pass 시간과 작업량을 수집하고 `draw별 상세 CPU 계측 (추가 비용 발생)`를 켜면 map draw별 상세 scope도 기록한다.
각 JSON은 기본으로 현재 보관 중인 전체 프레임(최대 1200개)을 저장하며 `분석·표시 프레임 범위`와 독립이다.
`JSON 저장 범위 제한`을 명시적으로 켠 경우에만 `최근 프레임만 저장`의 개수로 저장 범위를 줄인다.
세션 전체를 무제한 누적하지 않는다. v3 additive metadata는 저장 시점의 build/adapter/viewport/camera/render 설정이며
모든 과거 프레임의 설정으로 간주하지 않는다. summary는 frame interval P50/P95/P99와 표본 유효율·누락 수를 제공한다.
v3의 additive `captureWindow`는 저장·보유·저장 범위 제외·Reset 이후 history 퇴출 프레임 수와 번호 범위를 기록한다.
저장 범위에서 제외된 retained frame의 최대 interval도 표시한다. 제외된 프레임은 저장 범위 제한을 끄면 포함할 수 있지만,
1200-frame ring에서 퇴출된 프레임은 복구되지 않는다. 긴 저FPS 구간은 직후 Capture를 끄고 GPU pending 회수 뒤 저장한다.
`저장 JSON` 탭에서 `목록 새로고침`으로 목록을 갱신하고 `선택 JSON 삭제`로 선택한 파일을 삭제한다.
외부에서 교체·수정된 선택은 다시 선택해야 하며 기존 파일 덮어쓰기는 거부한다.
CPU Self는 기록된 자식 구간을 제외한다. 선택 구간에 CPU scope 누락이 있으면 Self는 `--`로 표시한다.
GPU pass는 겹치는 inclusive timestamp 구간이다.
GPU 표의 `PS / frame`, `VS / frame`은 선택된 Shadow/NonBlend/SSAO/Lights/Blend/UI 패스의
셰이더 호출 수이며 ALU 연산 수가 아니다. 미지원·미선택·불완전 값은 `--`로 표시한다.
v3 JSON의 각 GPU scope에 선택적 `pipelineValid`, `psInvocations`, `vsInvocations`가 추가된다.
Capture를 끈 뒤에는 남은 GPU 결과 회수를 마치고, 설정이 바뀌기 전까지 패널 집계를 재사용한다.
GPU pending/미지원과 미관측 구간은 0ms로 해석하지 않는다. `Updated, not submitted`는 같은
프레임에 평가했지만 성공한 model draw가 없는 경우이며 frustum 밖 판정과 다르다. Server 권위
navigation 시간은 별도 프로세스의 기존 `[RoomPerf]` 로그 `Nav...` 필드로 확인한다.
`ImGui` 탭은 각 툴의 Build/Update, DX11 업로드·제출, platform viewport와 Present를 나누어
표시하고 draw/vertex/index/upload 작업량을 함께 보여준다. JSON 저장은 창을 닫아도 완료 처리된다.
`Picking.Readback`은 MapTool/Effect Tool/F1 이동 피킹 요청 때만 현재 화면 한 픽셀을 읽는 경로다.
일반 프레임의 전체 viewport readback은 하지 않으며 요청의 GPU 대기는 `Picking.MapWait`, 복사량은
Workload의 picking readback counters로 확인한다. `UI.Runtime.*`은 제품 HUD/UI 업데이트이고 ImGui Build와 구분한다.
Character Select의 playable class 모델과 presentation 문서는 기존 CModel worker 준비 뒤 main prototype commit으로 반영한다.
준비 중 기존 캐릭터를 유지하고 최신 선택을 처리한다. 레벨 전환은 취소된 준비·자원 해제의 완료를
프레임마다 확인한 뒤 진행한다. `CharacterAssets.*`와 `Model.Load.*`로 worker 준비, main commit,
decode/mesh/material/bone/animation 비용을 구분하며 총 준비 시간과 main frame 정지는 서로 다른 지표다.
Debug x64는 외부 ImGui core/backend 여섯 소스와 `Profiler.cpp`, `Shader.cpp`,
`MapAssetRenderUtils.cpp`, `Effect_Playback.cpp`, `Effect_Distribution.cpp`에 `/O2 /Zi`를 적용한다.
해당 파일은 명령 재배치·local 변수 생략 때문에 stepping이 제한되고 `/RTC`와 Just My Code를
사용하지 않는다. `_DEBUG`, Debug CRT, ImGui assert, D3D debug layer와 다른 소스의 Debug 설정은 유지한다.

F1의 `Character Select Movie`와 Action Workbench의 `World → Character Select`는 `Data/Rendering/Authored/CharacterSelectFloorSwap.json`의 11개 바닥 Category와 같은 Level 선택을 사용한다. 초기값은 입장 class이며, Play는 현재 Category의 class를 검증해 재생한다. 영화 선택은 Server 캐릭터 class와 독립이고 미연결·준비 실패는 해당 Category의 이유를 표시한다. Guardian은 `10 Dragon Human`에서 선택한다. 사용자가 옮긴 바닥은 유지하고 영화는 배우·카메라·FX와 원본 WORLD 무대를 사용한다. `Data/Camera/ClassSelection.cinematics.json`의 scene별 optional `backgroundAreaId`가 배경을 정하며, 생략하면 registry의 기존 presentation Area(SL10)를 사용한다. 배경은 고유 Area별로 한 번 준비하고 현재 재생 scene의 배경만 표시한다. 한 배경 실패는 다른 class의 Play를 막지 않는다. Pause·시간 탐색·Stop은 현재 재생을 제어하고, 다음 Play는 새 선택을 사용한다.

Character Select의 `Effect Tool V1 → All Effects → World → Character Selection Movies → Open Editor`는
Movie Effect의 Element를 같은 배우 애니메이션과 함께 편집한다. `Model View`의 Intro/Loop Effect
목록과 `Play All`·Pause·Stop·시간 탐색은 기존 Movie owner를 사용한다. `Timeline / Camera`의
Camera Box Detail에서 Eye·Look at·Up·FOV를 입력하고 `Apply camera live`로 현재 시각에 반영한다.
camera box 구간이 같으면 재생을 유지하며, `Save movie`와 Effect의 `Save Changes`는 각각의 정본을
저장한다. 임시 preview·저장·게시와 사용자 화면 확인의 세부 경계는
`.md/TEAM/ANIMATION_TOOL_OWNER_HANDOFF.md`의 World Movie 계약을 따른다.

F1 `Balance Test`는 Players/Skills/Damage/Bosses/Madness/Stagger/Pattern damage의 Server 실효 숫자를
편집한다. class·slot·skill·pattern 검색과 ALT_V 필터를 제공하며 Skills의 연결 damage profile도 같은
draft에서 편집한다. `Reload Server Values`는 명시적으로 draft를 버리고 Server 값을 다시 읽는다.
`Save + Apply`는 typed command로 Server에 최대 128개 변경을 보내고 numeric revision/이전값 검증,
canonical source·provenance·bootstrap 원자 저장과 전 room 활성화를 한 요청으로 수행한다.
성공 시 모든 Client는 F1 창이 닫혀 있어도 numeric snapshot으로 skill 비용·범위와 HUD를 갱신한다.
접속 Client에 Python/PowerShell이나 저작 파일 쓰기 권한이 필요하지 않으며 Server/Client를 재시작하지 않는다.
Server PC의 `LOSTARK_PROJECT_DATA_ROOT`는 해당 배포의 `Data`여야 한다. 오류·stale revision은 저장본과
활성값을 보존하고 draft를 남긴다. presentation/패턴 구조 편집은 기존 Valtan/Kouku 저작 경로를 유지한다.
세부 단위와 영속 저장은 `.md/TEAM/BALANCE_TUNING_AND_HOT_RELOAD_CONTRACT.md`를 따른다.
Retail Damage의 optional `bossHealthBarDamage`는 기본 0이며, 양수는 ACTIVE 스킬 한 번의
보스 피해를 대상 피해 기준 HP·전체 체력 줄 수 기준으로 고정하는 기믹 시험값이다. 다단히트에
총량을 나누고 치명타·피해 편차·버프·방어 배율을 다시 적용하지 않는다. 명중·무적·실드는
기존 판정을 유지한다. 보스 profile의 optional `damageReferenceHp`가 없으면 최대 HP를 사용하고, 명시하면 실제 최대 HP와 분리된 기준으로 피해를 고정한다. 발탄 본체는160줄/HP2100000000, 피해 기준741285439이며 유령197222731/40줄은 유지한다.
0으로 저장·게시하고 Server를 재시작하면 기존 피해 공식으로 돌아간다.
`Debug (3s)`와 `Release (Retail)`는 현재 방의 서버 정책을 즉시 바꾸며
새 방은 3초로 시작한다. 기존 0초 평타·콤보는 유지하고 일반 캐릭터 스킬의 양수 쿨타임만 3초로
맞춘다. Release 버튼은 ALT_V 300초 등 게시된 Retail 정의를 사용한다. 진행 중 쿨타임은 원래
시작 tick을 기준으로 다시 계산하며 이미 끝난 쿨타임은 되살리지 않는다. 다른 방과 특수 기믹
스킬은 바꾸지 않는다. 버튼의 Debug/Release는 빌드 구성이 아니라 선택할 정책 이름이다.
이 선택은 JSON 저장·Publish 없이 방 snapshot으로 전파되고, 숫자 편집·게시와 별도이다.
현재 protocol 109는 Retail buff/shield, 방 cooldown 정책과 실제 duration tick, Kill Boss를 포함하므로
Server와 Client를 함께 빌드·재시작한다.
`Kill Current Gate Boss`는 공용 panel 및 F1 Valtan/KoukuSaydon Arena에서 같은 Server 명령을 사용하며
현재 관문 primary boss의 HP를 0으로 만들고 정상 사망·clear·Encore 경로를 Debug/Release 모두 실행한다. 명령이 컷씬 대기시간이나 클리어 연출을 건너뛰지는 않는다.

발탄 Pattern 저작 정본은 `Data/Valtan/Valtan.gameplay.json`과
`Data/Valtan/Valtan.presentation.json`의 strict stable-ID join이다. gameplay source는 Server stage,
branch, motion, collider와 player reaction을, presentation source는 ordered Animation occurrence와
Effect/Camera invocation을 소유한다. 전용 projector가 두 source를
`Data/Encounters/Valtan/ValtanEncounter.json`, `Valtan.patternbindings.json`,
`Valtan.patterneffectcues.json` 등 제품 문서로 투영한다. generated binding/cue 문서는 read-only이며
Tool에서 직접 저장하지 않는다. 제품 Arena와 `CValtan`은 admitted Product만 소비하고 authoring source를
두 번째 runtime으로 해석하지 않는다. 각 stage animation은 `EXACT`, `HOLD_LAST_POSE`,
`LOOP_TO_STAGE_END` 중 하나의 종료 정책을 사용한다.

F1의 `Action Workbench`는 Boss에서 Valtan/KoukuSaydon을 선택하는 공용 저작 셸이다.
Sequencer·Patterns·Composition Resources·Box Detail·Preview 창과 ruler/box/trim 조작을 공유하고,
보스별 문서·draft·선택·Save owner는 각각 유지한다. Boss 전환으로 다른 보스의 draft를 다시 읽지 않는다.
쿠크/발탄 아레나에서 다시 열면 현재 아레나의 보스 계열을 선택하며 같은 쿠크 계열의 관문 선택은 유지한다.
바로 아래 `Open Sequencer Benchmark`는 같은 ImGui 구성·기본 배치를 쓰는 독립 연출 편집기다.
목록 창은 `Composition Sequencer`이며 저장은 `Data/Compositions/Sequences/KoukuSaydonSequenceComposition.json`이다.
Action 원본과 저장 ID·창·draft를 분리하고 동일 Preview backend를 한 번에 한 편집기만 소유한다.
`Composition Camera`의 `Reload Cameras`는 카메라 저작 문서를 명시적으로 다시 읽는다. 실패한 최초 로드는
프레임마다 재시도하지 않으며, 원본을 고친 뒤 이 버튼으로 재시도한다. 미저장 camera draft는 먼저 Save한다.
연출 편집기의 Save/Preview는 제품 패턴 게시·Server Play와 연결하지 않는다. 파티 생성은 후속 Summon/Logic 범위다.
쿠크 local Preview가 재생 중일 때 변경 내용을 Save하면 이전 재생 문서를 중단하고 cursor를 보존한다. 다시 Play하면 저장한 위치·구간을 사용한다. 편집 뒤 Scrub/Resume도 변경 전 문서를 재사용하지 않으며 새 Preview 준비 실패는 이전 소리까지 중단한다. Server가 고정한 Complete Play 문서는 이 local 갱신 대상이 아니다.
Resources는 여섯 보스 몸체의 실제 Animation clip을 WModel 헤더에서 읽으며 현재 preview 모델과 무관하게
목록을 표시한다. clip 선택은 Animation Tool 창을 열지 않고 기존 preview backend를 사용한다.
Valtan session은 하나의 playhead 위에 Animation·Collider·Effect·Sound·Camera·World 관계를 표시한다. `CBalanceTool`의 동일
joined draft를 통해 Sequence slot, Stage clock/gap, Server collider/hit schedule, Counter→Groggy edge,
`RELEASE_GRABBED_PLAYERS` speed/duration/yaw를 편집한다. Effect invocation Details는 exact animation
occurrence에 대해 source start/end, stop/repeat, anchor/follow, local transform과 scale policy를
`Data/Valtan/Valtan.presentation.json`에 add/update/remove한다. invocation 편집은 연결과 배치를
소유한다. Effect asset 내부 element deep-link는 Save/Publish/Reload된 exact admitted occurrence와
전체 cue field가 일치할 때만 해당 `Data/Effects/Authored/*.effect.json`을 Effect Tool에서 연다.
draft-only row를 asset-only fallback으로 열지 않는다. Animation Clip Tool은
실제 모델 pose preview와 Create Pattern intake adapter로만 재사용한다. 로컬 draft preview는 Product
cache를 덮지 않으며 실제로 seek/stop이 연결된 lane과 inspection-only lane을 구분한다.
발탄 Save는 기존 split source와 generated Product의 writer와 reload를 사용하며, Server runtime publish는
별도 선택이다. 쿠크 Save는 `Data/KoukuSaydon/Gate1/KoukuSaydonComposition.json` 단일 파일의 CAS 원자 저장이다.
쿠크의 Append·Save·timeline은 발탄 PatternTree/Balance/Sound admission을 호출하지 않는다. Server runtime 활성화는 별도이며 같은 immutable
revision이 Server-active로 확인되기 전에는 Complete Play와 exact Restart를 막는다. admission 실패 뒤
보존한 view는 진단용 read-only이고 모든 Save/재생/Server mutation을 막는다. 사용자 수동 화면 확인
전에는 창 resize나 visual fidelity를 PASS로 기록하지 않는다.

KoukuSaydon Arena는 Release에서 게시된 Pattern/Sequence의 V1/V2 Effect와 enabled World 자원을
입장 전에 모두 준비한다. Debug는 클래스·marker·BossCatalog의 기존 선준비를 유지하고 추가
전체 raid 자원은 기존 lazy 경로로 준비하므로 첫 패턴 재생 때 준비 지연이 생길 수 있다.
설정별 준비 시간은 `Client/Default/EffectFailure.user.log`의 `Kouku.Loading.*`와
`Kouku.Arena.Ready`를 구분해 확인한다.

KoukuSaydon Arena의 관문 보스는 `Data/Worlds/LV_LUT_MIDNIGHTC_ED/Gameplay.world.json`의 disabled boss
placement(`boss.koukusaydon.g1.saydon`, `g2.big-saydon`, `g2.kouku`, `g3.saydon`, `bingo.saydon`)이며
`BOSS_KOUKUSAYDON_*` archetype이 `ENCOUNTER_KOUKUSAYDON_G1`을 공유한다. Debug F1 `KoukuSaydon Arena`의 관문
버튼이 typed Server 명령으로 이전 관문 보스 despawn → placement spawn → 플레이어 teleport를 보낸다.
spawn·teleport 성공 응답 후 HUD focus와 audition target을 확정하며 대기 중 새 관문·재생 요청을 막는다. 관문 보스는 brain 없이 IDLE로 대기하며 Boss Tool `Play Isolated`/`Start Full
Pattern`과 F1 Complete Play가 audition target 보스에서만 재생한다. Kouku Product pattern은 projector가
`Data/Actors/BossCatalog.json`의 `bodyModel` join으로 `bossArchetypeIds`를 투영하고 publisher가
`PATTERNBOSS` 행으로 실으며, Server는 선택 패턴의 target 보스 archetype이 그 목록에 없으면 audition을 거부한다.
기존 Play All은 저작 순서를 유지하면서 대상 body에 맞는 Product 패턴만 재생하고, 맞는 항목이 없으면 거부한다. 관문
spawn/despawn·teleport는 Debug Server 전용이다. 보스 spawn은 저작 좌표가 보행 가능 셀이면 그 XZ를 유지하고
높이만 navgrid에서 샘플하며, 비보행 셀만 가장 가까운 셀 중심으로 투영한다(이 Area의 셀은 4m).
플레이어는 `PLAYER_SNAPSHOT`의 광기 게이지(`iCurrentMadness/iMaximumMadness`, 쿠크 최대치는 게시 policy의 100)와
`eMadnessForm`을 받는다. `CLOWN`이면 `CClientReplication`이 class 변경과 같은 transaction으로 같은 entity를
MN_RPCT_03 광대 몸체(`Spec_KoukuSaydonClown`, idle/run만)로 교체하고 퀵슬롯은 replicated class를 계속 쓴다.
F1 `KoukuSaydon Arena`의 `Change to Clown`/`Return to Player`는 Debug typed 명령
`C2S_DEBUG_SET_MADNESS_FORM`으로 Server가 소유한 form만 바꾸며 Release는 typed 거부를 돌려준다.
광기 HUD 바는 `CCombatHUDViewModel::Get_KoukuGimmick()`의 Server 수치를 읽으며, 상태 임계값 49/100은
최대치 대비 백분율로 적용한다. F1 `Kouku UI Preview`를 명시 활성화한 동안만 표시값을 덮어쓰고,
해제·session reset 시 최신 snapshot으로 돌아간다. 게이지가 차면 Server가 15초 CLOWN과 POLYMORPH HUD를
확정한다. 실제 HP 손실은 최대 HP 대비 비율에 `Madness.damageGainPercent`를 곱해 충전하며 작은 피해의
소수 잔여값도 누적한다. 공·인형은 살아 있는 damageable WORLD cue의 접촉 충전을 사용한다.
`Balance Test -> Madness`에서 공식과 원본 근거를 보고 피해·공·인형 배율을 저장·게시한다. 상세 schema와
원본/PROJECT_TUNED 구분은 `.md/TEAM/BALANCE_TOOL_OWNER_HANDOFF.md`를 따른다.
마리오 1~4는 패턴 entry와 기존 Intro trigger 모두 Server에서 이미 CLOWN인 플레이어만 승인한다.
마리오 중 변신 유지 시간이 끝나면 퇴장 뒤 일반 형태로 복원하며, Debug의 무기한 광대는 유지한다.
패턴 입장은 Gate 3 Pattern의 ENTER_AREA box가 Collider region을 갖고 sole Success가 `MARIO_ENTER`일 때
그 box로 들어가며 completion chain은 선택이다. `MARIO_ENTER`의 optional `marioStage` 0..4는 0이면 방의
live counter, 1..4면 저작 단계이고 요청의 test stage가 우선한다. 0이 아닐 때만 문서·projection·
`PATTERNLOGICOUTCOME` 11번째 field로 실리므로 기존 행과 bootstrap은 byte 동일하다. chain 없는 입장은
`startMs+durationMs`와 패턴 완료에서 portal을 닫고 Client hold를 게시하지 않는다. Play Preview와
Sequencer Play는 타임라인 cursor에서 로컬 표현을 재생하며 Pause/Resume과 scrub를 지원한다.
실제 chain·Mario 입장·Collider 판정은 Play Pattern의 draft 검증과 Server 승인 뒤 실행한다.
이 임시 실행은 Save/Publish와 별개이며, 서버 준비·재생 중 로컬 재생 전환은 Stop Pattern 뒤에 한다.
protocol 85는 그대로지만 Gameplay bootstrap 행과 Composition 문서 key가 바뀌므로 Server/Client를 함께 빌드·재시작한다.
마리오에서는 Server가 정한 구간별 고정 진행선으로만 ←/→ 왕복한다. 카메라와 마우스로 깊이 방향을 조종하지 않는다.
Debug ↑는 기존 건너가기 또는 같은 진행선 점프다. ↓/Shift 점프/마우스 이동/일반 스킬은 차단한다.
키 해제 또는 300ms 입력 만료 시 서버 이동이 정지한다. 기존 퇴장·다른 F1 이동·책 컷신 배치는 전용 상태를
해제하고 입장 전 외형을 복원한다. 조작·패킷·착지 조건은 팀 인터페이스 사용서 4.2절이 정본이다.
마리오 1~4의 빨강·파랑·노랑 원본 공은 Q 뿅망치로 터진다. Server 권위이며 공은 엔티티가 아니라
`Publish-WorldGameplay.ps1`이 worldbootstrap v11의 `MARIOBALL` 행으로 싣는 좌표다. 행의 슬롯 번호는
`world.sequence.instance.marioN.source.layoutM`의 바인딩 인덱스와 같은 순서이며 부트스트랩 파서가
연속성을 검사한다. `Resolve_MarioHammerHit`이 몬스터와 같은 전방 120°·2.4m 원뿔(공 반지름 0.47m
가산, 높이 창 1.2m)로 판정해 `PLAYER_SNAPSHOT.iMarioPoppedBallMask` 비트를 세우고, 한 색의 공이 그
레이아웃에서 전부 터지면 `iMarioCurseReleasedMask`가 그 색 비트를 세운다. Client는 그 비트로 배치를
`CWorldSequencePlayer`의 억제 집합에 넣어 숨기고 `boss.kouku.ball.smoke.<색>_1` 연기를 한 번 재생하며
`빨간/파란/노란 인형의 저주 해제` 문구를 화면 중앙에 3초 표시한다. 뿅망치 접촉 틱은 카드미로와 공용인
`HAMMER_HIT_TICK_OFFSET`이며 실측 스윙에 맞춘 30틱(1.0초)이다. 이 배치는 현재 protocol 85를 쓰므로
Server와 Client를 같은 버전으로 함께 빌드·재시작한다.
카드미로 문양 몬스터는 Server 권위다. 미로 중앙의 `cardmaze.telescope` 상자(`claimCardMazeTelescope` trigger action,
Kouku world만 허용, 밟거나 `G`를 눌러도 아무 일 없음)를 MAZE 모드 뿅망치로 먼저 가격한 플레이어가 망원경 담당이 되고, 그 순간
`CKoukuCardMazeRuntime`이 나머지 살아 있는 플레이어(최대 3명)에게 4문양 중 3개를 서로 다르게 랜덤 배정한 뒤
문양당 `MONSTER_KOUKU_CARD_*` 1마리를 CardMiro 네비 격자의 중앙과 연결된 통로 칸(중앙 5m·플레이어 4m·서로 3m 이상)에
`Spawn_Monster`로 생성한다. MAZE 모드 뿅망치는 누른 지 12tick에 전방 120°·2.4m를 한 번 판정하며 자기 문양 목표만
한 방 처치·즉시 despawn하며 데미지 숫자 대신 처치 위치에 `<문양> 조각 x N`이 떠오른다. 이 표시는 protocol 71의
`DAMAGE_EVENT.eCardMazeSuit`가 문양을, `iAmount`가 누적 수를 실어 보내고 Client는 자기 문양만 그린다.
뿅망치는 저작된 3초 스윙 클립을 그대로 유지하되 머리가 닿은 tick 이후에는 이동 명령이나 다음 Q가 회수 동작을
취소한다. 연타 간격은 `KOUKU_MAZE_HAMMER_COOLDOWN_MS` 400ms다. 탈출 이동이 같은 INTERACTION 상태를
빌리므로 `CardMaze.transferStartTick`이 0일 때만 뿅망치로 판정·취소한다.
3스택 전에는 다음 목표 1마리가 랜덤 보충된다. 첫 유효 타격은
`cardmiro.march.instance.from{3,6,9,12}.lane{1..9}` 36개를 서버 시계로 반복 시작한다. worldbootstrap v10의
출발/도착/지연/기간은 저작 WorldSequence에서 publisher가 투영하며 접촉도 이 경로로 판정한다.
중앙 반경 5m는 안전하고 바깥 세토 접촉은 본인 스택과 출구를 취소하고 목표를 다시 배치한다.
`PLAYER_SNAPSHOT`의 기존 문양 4필드와 `CardMaze`의 관전/탈출/개인 출구/행진·암전 시계를 protocol 71로 복제한다.
네 프로파일은 트리거가 참조하지 않는 잠자는 group `spawn.kouku.cardmaze.profiles`가 Kouku bootstrap에 싣는다. Client는
표시만 하며(`[ TELESCOPE ]`와 `하트/스페이드/클로버/다이아 조각 x N` HUD 텍스트, 처치 위치에 떠오르는 같은 조각 텍스트, 문양 플레이어·병사 발밑 Decal), 망원경 담당의 카메라는
`camerashots.json`의 `cardmaze.telescope` shot(priority 1000)을 관전 flag가 켜진 동안 잡는다. 기본 미로 시점은
`cardmaze.follow`다. 다인 플레이와 Release의 망원경 담당은 문양을 받지 않는다. Debug Server의 방에 정확히 한 명일 때는 상자 타격자가 HUNTER 문양과 망원경 시점을 함께 받아 혼자 테스트한다. 이때만 관전 중 이동과 중앙 밖 관전 유지가 허용되며 첫 유효 병사 타격부터 세토 행진·접촉 초기화·출구 규칙을 그대로 적용한다. 상자 재가격은 재시작이 아니라 관전 토글이다.
3스택 개인 출구 진입은 1.2초 암전의 18tick째 중앙 이동을 commit한다. 탈출자도 중앙 상자를 가격해 관전을 독립 토글한다.
살아 있는 참가자 전원이 탈출·중앙 집결하면 동일 암전으로 disabled 설정 행 `cardmaze.return`의 movePlayer 목적지로 이동한다
(기본 기존 2관문 위치, MapTool World Gameplay에서 조정). `cardmaze.mark.heart/spade/club/diamond`는 플레이어와 병사 발밑,
`cardmaze.exit.heart/spade/club/diamond`는 서버 개인 출구 위치에 같은 네 문양 Decal을 표시한다. 기존 춤 연출의 문양 DDS를 재사용하되
전용 `cardmaze.symbol.*` leaf를 쓰며 기존 춤 group은 변경하지 않는다. 런타임 표시는 상태 수명 동안 유지하고 탈출·사망·despawn·초기화 때 제거한다.

F1 카드미로 MAZE 진입은 선택한 일반 플레이어 몸체를 유지한다. 기본 `cardmaze.follow` eyeOffset은 [0,8.4,-6]이며 망원경 전체 시점과 별도다. `cardmaze.telescope`는 triggerBox이고 같은 XZ의 STATIC Deploy 배치 8(`DEPLOY_ITR_10073`)이 망원경 메쉬만 표시한다. 원작 트리거 2201/2202처럼 살아 있는 MAZE 모드 플레이어가 CardMiro 영역에 있으면 30tick 뒤 Server가 망원경 자리에 `MONSTER_KOUKU_CLOWN_BOX`(NPC 480720 삐에로 상자, spawn tag `cardmaze.clownbox`, 잠자는 `spawn.kouku.cardmaze.profiles`가 profile 배포)를 `Spawn_Monster`한다. 시작 전 MAZE 망치는 이 상자를 일반 몬스터 데미지로 먼저 때리고(몸통 안에서는 방향 무관), 상자가 죽기 전에는 망원경 획득을 막는다. 영역에 MAZE 생존자가 없거나 카드미로가 초기화되면 살아 있는 상자를 제거한다. Client는 살아 있던 상자가 사라졌거나 역할이 배정된 뒤에만 Deploy 8을 표시하고 HUD 안내를 상자/망원경으로 바꾼다. 이 흐름은 protocol을 바꾸지 않는다. 중앙 OBB 내부에서는 방향과 무관하게 Q의 망치 판정을 받고, 외부는 높이·거리·전방 조건을 검사한다. G는 이 획득 경로에 사용하지 않는다. 시작 전 Q 안내를 HUD에 표시한다. 일반 플레이어의 망치 애니메이션 바인딩은 광대 전용 binding을 임의 재사용하지 않는다.

`Data/Compositions/Bosses/*.bosscomposition.json`은 Effect, Sound, collider 값을 다시 소유하는 거대
JSON이 아니다. 기존 typed owner의 경로와 coverage, stable Pattern index를 묶는 source manifest다.
`Data/Compositions/Sequences/*.sequencer.json`도 Camera, World, Effect, UI 본문을 복제하지 않고 하나의
arena clock과 stable owner reference만 소유하는 scheduling facade다.
`Tools/CompositionPipeline/Publish-Compositions.ps1`은 이 graph를 strict join해
`Client/Bin/DataFiles/Compositions`에 resolved read model과 receipt를 만든다. 생성물 안에 함께 보이는
Stage와 cue 값은 파생 projection이며 새 정본이 아니다.

현재 `Valtan.bosscomposition.json`은 `SHADOW`, `KoukuSaydonGate1.bosscomposition.json`은
`REFERENCE_ONLY`, `ValtanArena.sequencer.json`과 `KoukuSaydonArena.sequencer.json`은 `SHADOW`이고 모두
`runtimeEligible=false`다. 이 manifest는 공용 Workbench 창을 열거나 편집하기 위한 선행 입력이 아니다.
`CSequencerTool`는 선택 session에 pane 명령을 전달하며 manifest inspection이나 generated resolved Product를
두 번째 timeline runtime으로 사용하지 않는다. Valtan은 기존 split owner, KoukuSaydon은 전용 Composition을
편집한다. 이번 공용 Animation Resources는 Valtan·Ghost·MN_RPCT_00/03/05/06·MN_RPCZ_00을 제공하며
다른 rig의 clip은 preview할 수 있지만 선택 보스 본체의 clip만 해당 보스 Pattern에 Append한다.
MN_RPCT_03은 RPCT_00/05와 같은 165본 rig의 무채색 세이튼 본체이며 자체 AnimSet이 없어 MN_RPCT_00 PSA 249클립을
`rpct00_` prefix로 cook한 reference-only preview body다. Server profile이나 boss archetype은 없고, 플레이어의
`PLAYER_MADNESS_FORM::CLOWN` 아바타 몸체로만 `CKoukuSaydonPresentationAssetService::Ensure_ClownBodyPrototype`이
admission한다. Workbench의 "대형" 이름 action preview는 catalog `bodyModelPreScale`(대형 세이튼 / MN_RPCT_06 preview
0.017) 비율과 catalog 뿅망치 배율·회전을 그대로 써서 스폰된 보스와 같은 크기로 보인다.
로컬 preview는 아레나의 복제된 플레이어 주변 collision-off 모델이고 Server 보스 본체 재생과 구분한다.
쿠크 Effect/Sound/Camera/Profile/Light/Summon 저작·family 실행은 Animation 연결과 별도 구현 범위다.

Pattern Sound cue는 exact occurrence dependency와 canonical read generation을 확인한 뒤 Sound owner에
별도 CAS 저장한다. Pattern source와 하나의 atomic writer라고 표시하지 않는다. committed Sound source의
runtime 적용은 exact Pattern revision이 Server-active가 된 뒤 명시적 `Retry Apply`로 수행하며 그 전에는
Complete Play, Restart, Next를 runtime-ready로 표시하지 않는다. consumer reload 전·후 revision을
비교하고 성공 receipt도 exact Server revision에 고정한다.

Debug F1의 `Effect Tool V1`과 `Effect Tool V2`는 각각 독립 창·입력 focus·닫기 상태를 갖는다.
두 도구의 `Model View → Animation Library`에서 Character/Boss/World 목록을 열고 모델·clip을
선택한다. `Load Model`, `Add Animation`, `Add & Play`는 기존 Character Preview와 Effect sequencer를
사용한다. World의 native clip과 Object Motion, 전체 Effect occurrence와 Element 본 부착의 저장
범위 및 Kouku Collider의 `Load anchor model` 사용법은
[Animation Tool 인계](.md/TEAM/ANIMATION_TOOL_OWNER_HANDOFF.md#effect-모델애니메이션과-본-선택)를 따른다.
V1의 `All Effects`는 direct-authored Player Product cue와 Valtan pattern cue를 같은 저작 tree로 연다.
V1 Model/Summon detail의 `Loop Animation`은 cue window 안에서 clip만 반복하고 이동은 계속한다.
`Hold Last Frame`과 동시에 켤 수 없으며 저장 문서의 생략된 `loop`는 false다. 한 문서는 ModelCue를 최대 16개 가진다.
Artist D full restore는 앞쪽 두 호랑이, LanceMaster ALT V Full은 네 animation clip과 말·camera를 한 시간축으로 재생한다.
원본 MeshParticle의 Follow Attachment에서 socket offset/rotation을 편집하면 해당 stable element의 anchor만 변경한다.
V2는 기존 leaf/group·target attachment 편집을 소유하며 CPU draft와 저장 경로를 유지한다. Player의 skill과 Valtan의 pattern은 같은 최상위 저작 단위다.
Valtan pattern을 열면 master가 가리키는 Product cue와 stage-authored reference를 중복 없이 나열하고,
combat-object/도넛 같은 재사용 asset은 최상위 `INDEPENDENT EFFECT` tree에 한 번만 노출한다. 그 아래에는
semantic stage와 ordered clip occurrence를 표시한다. Open은 Valtan 모델과 해당 animation을 함께
stage하고, `Play Authoring Timeline`은 선택한 pattern 경로의 모든 stage body animation과 Effect clock을
같은 시작점에서 재생한다. 이때 선택 Effect의 Product cue가 가진 global stage offset, anchor/follow/local
transform과 stop window를 보존한다. `SERVER_PATTERN_STAGE` 독립 Effect는 이 cue 경로를,
`SERVER_COMBAT_OBJECT` 독립 Effect는 replicated world root 경로를 사용한다. saved 문서 decode는
Open/Play 전까지 지연한다.
도넛도 `SERVER_COMBAT_OBJECT`이며 100ms foreground 뒤 2600ms 동안 독립적으로 유지된다.
`BossCatalog` v5는 본체/유령의 model admission scale을 구분하고, v8은 무기 row마다
`weaponModelPreRotationDegrees`(pitch/yaw/roll, 무기 없는 row는 null)로 socket 전 회전을 굽는다. 유령 finale와 사망 제거를
사용하려면 gameplay bootstrap v26과 현재 protocol v102의 Server/Client를 함께 빌드·배포해야 한다.
중앙 cue anchor, 유령 Resources 상대 경로, 포탈·잡기·사망 lifecycle은
`.md/TEAM/발탄인수인계서.md` 11.9~11.10에 정리한다.
Debug F1 `Valtan Arena`의 위치 이동 버튼 아래 `Axe Transform`에서 본체/유령 도끼의 위치와 회전을
즉시 조절한다. Save는 `Data/Actors/BossCatalog.json` v8의 optional `weaponSocketTransform`에
`positionMeters`와 `rotationDegrees`(pitch/yaw/roll)를 저장한다. 없는 값은 영점이며 기존 모습을 유지한다.
저장은 최신 문서에 변경 축만 병합하고 같은 축의 동시 수정은 거절한다. Save + Publish는 기존 Balance
publisher로 Server presentation generation까지 갱신한다. Server 재시작·재입장 전 기존 generation은 유지되며,
편집 중인 Client 도끼는 즉시 반영된다. 이 값은 표현용 socket 보정이며 Server 피해 판정은 바꾸지 않는다.
phase band는 Server encounter 메타데이터이며 All Effects의 반복 tree나 stage 숨김 filter로 사용하지
않는다. 두 owner는 같은 Mesh, Sprite, Mesh Particle, Sprite Particle, Local Decal, Trail/Ribbon family를
사용한다.
Save는 선택된 direct-authored Effect 하나를 원자 저장한 뒤 같은 catalog revision의 prepared target을
stage/validate/commit한다. 실행 중 occurrence는 이전 immutable document를 끝까지 유지하고 다음 spawn부터
새 document를 사용한다. 준비나 renderer commit 실패 시에는 compare-and-swap으로 저장 파일도 이전 bytes로
복원하고 이전 Product pointer와 cache를 유지한다.
`Data/Effects/EffectCatalog.json`과 `Data/Effects/Authored/*.effect.json`이 제품 Effect의 단일 입력이며,
Editor Save 직후의 다음 재생과 다음 Client 실행이 같은 authored 파일을 소비한다. schema·catalog·source batch는
`Tools/EffectPipeline/Validate-EffectSources.ps1`로 검증하고 다른 폴더로 복사하거나 publish하지 않는다.
Resources는 팀장 Drive 물리 입력이므로 명시적으로 실행한 validator는 Git 비추적 파일을 그대로 검사한다.
기존 `-AllowLocalResources`와 `-AllowLocalEffectResources`는 과거 명령 호환용으로만 남아 있으며 생략해도
안전한 상대 경로, 파일 실재, DDS/WModel 내용과 로컬 파일 수를 같은 강도로 검사한다. 이미 Git index에
있는 최소 dependency는 기존 index/LFS identity 검사도 유지한다. 이 검증은 Git만으로 리소스 배포가
가능하다는 PASS가 아니며 파일을 stage/upload하지 않는다.
v15의 고급 trail/light projection도 같은 authored 문서의 typed `runtimeCarrier`에 inline 저장한다. runtime 재생은
별도 Tool renderer 없이 `CEffectCatalog -> CEffectPresentationService -> CEffectObject` 한 경로만 사용한다.
V1 Product 문서가 참조하는 DDS/WModel dependency closure는 팀장 Drive의
`Client/Bin/Resources` 같은 상대 asset ID에 있어야 한다. Git clone/pull은 Effect binary를 전달하지 않으며,
팀원은 실행 전에 필요한 물리 리소스를 같은 경로로 전달받는다.

쿠크 Effect 물리 정본은 `Client/Bin/Resources/Effect/KoukuSaydon`이다.
`Meshes`, `Textures`, `Screen`, `WorldObjects`를 이 폴더 아래에 전달하고 V2 Effect 슬롯과
World Object의 모델·texture는 `Effect/KoukuSaydon/...` 상대 asset ID를 저장한다.
Effect Resource Library와 World Object Tool의 물리 목록은 이 폴더를 재귀 검색한다.
Character/UI/Sound의 기존 `KoukuSaton` 경로와 원본 package 이름은 별개의 계약이다.

#### Artist F와 Effect 화면 검증은 사용자 전용

- 에이전트는 Client UI를 자율적으로 실행·조작하지 않고 화면을 직접 캡처하거나 스크린샷을 만들지 않으며, visual fidelity를 대신 판정하지 않는다.
- 사용자가 대화에 첨부한 스크린샷이나 이미지를 분석해 달라고 요청하면 에이전트는 반드시 열람·분석해 형태·색·타이밍·밀도·궤적의 관찰 결과와 가능한 occurrence 진단을 보고한다.
- 에이전트가 수행하는 자동 검증은 빌드, 구조화된 로그, draw/resource/shader 수치 진단까지다. 최종 화면 판정은 사용자가 실제 Client에서 직접 수행한다.
- 에이전트는 실행 준비 후 Server CMD/Client 상태와 사용자가 직접 확인할 class/skill 경로를 전달하고 멈춘다.
- 사용자의 서면 판정이 없으면 `manual first pixel`, `eye smoke`, `visual PASS`, occurrence 승인을 완료로 기록하지 않는다.
- 일반적인 완성·복원 요청은 Client/UI 자율 실행·조작이나 화면 캡처를 허가하지 않는다. 요청받은 사용자 첨부 이미지 분석은 진단 입력이며 최종 visual PASS나 단독 admission 증거가 아니다.

연속 clip을 가진 스킬의 Product Effect는 stage 첫 clip 하나에 합치지 않는다. 각 시각 clip의
`effectref=asset` cue가 clip-local Authored 문서를 가리키며 Character가 이미 적용하는 `playMs`,
`playRate`, loop와 late snapshot catch-up을 그대로 사용한다. Product target 정본은 publisher가 네
class animevent에서 선택해 runtime catalog에 실은 `effectref=asset` ID membership이다. authoring-only
문서는 runtime catalog와 Character 준비 queue에는 들어오지 않는다.

Character 초기화는 cue/anchor/HIT metadata를 검증·commit하고 target ID만 process-global queue에
등록한다. 등록 frame은 resource 작업을 양보하고, 이후 `CMainApp` main-thread frame seam이 target을
최대 하나씩 JSON parse/drawable validation/budget/GPU prepared-cache commit한다. 실패 target만 같은
catalog revision에서 fail-closed하며 이미 준비한 target과 다음 target은 보존한다. 전투 중 Product
Spawn은 cache-only catalog lookup과 준비된 bundle만 사용하고 shader compile, model/DDS/vector-field
로드를 수행하지 않는다. prepared miss는 동기 fallback 없이 해당 cue만 거부한다.
Character Select는 Loader 시작과 함께 선택 class cue를 priority queue에 등록해 map/model load와 Effect
CPU 준비를 겹친다. activation은 현재 catalog revision의 선택 target만 terminal인지 확인하며 무관한
background pending은 진입을 막지 않는다. Product prepared record는 catalog document를 immutable shared
ownership으로 유지하며 Playback/Renderer attach는 revision/document identity를 재사용한다.

animevent v6 Effect cue는 위치 추적 `follow=follow|snapshot`과 방향 권위
`orientation=anchor|action_facing`을 분리한다. `action_facing`은 root anchor의 ACTIVE 스킬에서만
Server snapshot의 스킬 edge yaw/actionStartTick을 한 번 캡아 사용하며, HOLD나 world-root cue에는
자동 적용하지 않는다. v5 문서의 orientation 누락은 `anchor`로 읽히고 unknown token,
non-finite yaw, mirrored action-facing basis는 해당 cue만 fail-closed한다.

Character Select 내부의 Server 승인 class 변경도 local snapshot을 stable generation으로 stage하고 새 class
Product cue target이 settle된 뒤에만 기존 character replacement transaction을 commit한다. 준비 중
gameplay와 class/stage/create 입력은 차단하며 replacement 실패는 입력 정지 대신 Lobby 복귀로 격리한다.

Debug Lobby의 `Test`는 기존 Server 승인을 받은 뒤 새 제품 Level을 추가하지 않고 `LEVEL::DEVELOPMENT`를 격리된 Map Editor workspace로 연다. F1은 모든 Level에서 Developer Tools 표시만 토글하고 Map Tool 버튼도 Level을 전환하지 않는다. editor 모드에서는 수련장 런타임, 캐릭터, 네트워크 복제를 올리지 않으며 Character Select, Bern, Valtan, 원본 Training Map(`LV_SHS_RCARENA_D`)을 `Data/Maps/MapCatalog.json`의 정확한 source 경로로 stage 후 commit한다. 저장 대상은 `Data` authoring 문서뿐이고 `Client/Bin/DataFiles` 런타임 문서는 publisher만 교체한다. Area별 저장 정책과 맵 담당자 절차는 `.md/TEAM/AREA_DATA_LAYER_GUIDE.md`를 따른다.

Debug `Lobby → KoukuSaydon → F1 → Map Tool`에서는 현재 arena가 소유한 맵을 같은 편집기로 수정·저장할 수 있다. Test처럼 다른 Area로 전환하지 않으며 재생 중 target 변경은 Stop/Restore 후 수행한다. 원본 배치와 런타임 표시 상태를 분리해 저장하고, Server gameplay는 변경하지 않는다. 연결·저장 경계는 `.md/TEAM/AREA_DATA_LAYER_GUIDE.md`를 따른다.

Debug Bern/Character Select/Valtan/KoukuSaydon에서 `F1 → World Scene Tool`을 연다.
`Pick in scene`를 누른 뒤 UI 밖에서 한 번 클릭하면 live map의 LOD0 삼각형과 Deploy의
현재 static/skeletal pose 중 최근접 mesh를 선택한다. 목록 검색·선택과 Focus, 원본
placement/level, asset/WModel, mesh/material/hit XYZ 및 `Copy source selection`을 제공한다.
Esc/우클릭/F1 닫기/입력 소유권·Level 변경은 피킹을 취소하며 miss는 기존 선택을 보존한다.
World Level Tool의 `Pick in scene`도 현재 Area를 확인한 뒤 같은 World Scene Tool을 열어 다음 클릭을 전달한다.

현재 Bern 제품 로드는 원거리 geometry HLOD를 source별 오차·현재 mesh LOD 대비 strict index 감소·최소3개 보수적 draw 이득 조건으로 준비한다. 큰 atlas proxy는 `atlasEnabled=false`를 유지한다. 동일 geometry·재질/RNM의 전역 GPU cohort는 원본32m culling cell을 유지하며 제출을 모은다. GPU 적격 source도 native HLOD 후보로 검사하되, source별 1px와 상주 GPU LOD의 최소 index보다 strict한 감소를 요구한다. 후보 밖 잠재 가시 cohort member가 남는 mesh는 draw 절약으로 세지 않으며, 최소3개 원본 draw를 대체할 때만 claim한다. claim된 mesh만 GPU mask에서 제외하고 원본이 전부 대체된 mesh는 indirect 명령도 생략한다. CPU fallback mask는 정리하고 다른 cohort의 GPU 제출은 유지한다. HiZ admission은 mesh lane 수가 아닌 고유 active instance 수를 쓴다. 생성된 chunk 목록·실제 선택·실제 제출·게임 FPS는 별도로 확인한다. 구현·검증 범위는 `.md/GB/10-04/2026-10-04_BERN_SPATIAL_CHUNK_HLOD_RESULT.md`의 G34를 따른다.

Debug Bern의 World Level Tool → `Runtime chunks / HLOD`는 현재 생성된 정적 청크의 경계,
동일한 활성 재질 입력으로 묶인 원본 placement/asset, 근거리·원거리 index와 상태를 보여 준다.
`Show chunk bounds`와 `All chunks`로 선택/전체 경계를 표시하며 선택이 없으면 전체를 표시한다.
`Focus chunk`와 원본 ID 선택으로 검토한다. 표의 실제 제출 여부와 near/HLOD draw를 함께 확인하며
source group 수를 실제 절감 draw 수로 해석하지 않는다. `Merged chunk draws`와 `Distant HLOD`는 실행 중 비교용이며 저장된 rendering option을
수정하지 않는다. World Scene Tool에도 같은 모드 제어가 있다. 위치·가시성을 편집한 청크는 원본
제출로 복귀하며 맵 재로드 시 재생성한다. 성능 비교는 같은 카메라에서 overlay를 닫고 F7 Reset 후
모드별 독립 JSON을 저장한다. 구현과 검증은 `.md/GB/10-04/2026-10-04_BERN_SPATIAL_CHUNK_HLOD_RESULT.md`를 따른다.
선택은 기존 삼각형 질의를 사용하며 별도의 맵 편집 세션을 시작하지 않는다.

`Enable map placement editing`은 별도 Map Tool 실행 없이 기존 `CMapPlacementEditSession`을
연결한다. 이동·회전·signed scale·Visible, Undo/Reset, Duplicate/Delete duplicate를 제공하고
`Save Data + publish placements`로 Data 원본과 공식 Map publisher의 Placements scope를 소비한다. 미로드 원본 행,
미저장 draft와 외부 저장본을 보존한다. VALTAN_PHASE/backdrop/active borrower 경계는 유지한다.
Deploy는 가역 위치·회전·positive uniform scale·opacity/Reveal preview와 clip 선택·재생·정지·seek·loop를
제공하며 Stop/창 숨김에서 복원한다. authoritative 파괴 상태는 preview를 선점해 정상 적용된다.
SOURCE_EXACT Deploy 배치를 영구 저장하거나 Server state/navigation을 변경하지 않는다.
mapmotions JSON이 있는 Area는 기존 self-motion clock의 play/pause/seek/speed를 같은 창에서
검사한다. 원본 단위·활성이 미확정인 motion 행을 임의로 생성하지 않는다.
alpha holes·shader displacement·rendered LOD·animated raster cull과 CPU geometry hit는 구별하며
최종 화면은 사용자가 확인한다. 팀장이 저장한 rendering options는 도구가 변경하지 않는다.

F1 Tools → `Action Workbench`는 `Composition Actions`의 Boss / Character / Object / Sequence / World를
같은 Resources / Sequencer / Box Detail / Preview 창에서 편집한다. Boss와
Sequence는 관문 선택을 따로 기억하고, 대상 전환은 preview를 정리하면서 각 문서의 초안과 선택을
보존한다. 기존 Object/Sequence의 내부 열기 요청은 이 창의 해당 대상으로 연결한다.
`Open Effect Tool V1`, `Open Effect Tool V2`는 각각 기존 독립 창을 열며 함께 표시할 수 있다.
Action에서 Effect resource를 편집하는 명령도 해당 독립 Effect owner로 전달한다.
Windows 메뉴에서 창을 다시 열거나 배치를 초기화한다. Character는 실제 여섯 class의 inputSlot과
skillbindings를 조회한다. Animation 저장, Combat 저장과 Effect asset/clip cue 저장은 각각의
실제 정본 owner를 사용한다. 세부 저장·검증 경계는 `.md/TEAM/ANIMATION_TOOL_OWNER_HANDOFF.md`를 따른다.

Character Select에 Server 승인으로 입장한 뒤 `World → Character Select → Guardian Knight`에서
Play/Restart, Pause/Resume, Stop과 Intro/Loop 시간 탐색을 사용한다. Level의 동일
`CClassSelectionPresentation`이 `Data/Camera/ClassSelection.cinematics.json`과 게시된 SL00
WorldSequences를 소비한다. 약31.735초 도입부 이후23.003초 반복이며 camera는 SL10 원본 무대로
이동한다. SL00의11개 미리보기 바닥과 Server player 배치는 변경하지 않는다. Stop은 자기 camera와
배우·이펙트를 정리하고 기존 플레이 화면을 복원한다. 이 패널은 재생 제어이며 연출 데이터 저장은
제공하지 않는다. 누락·손상된 연출은 상태 메시지로 격리하며 Character Select 입장은 유지한다.

KoukuSaydon의 Object는 이 통합 창에서 기존 World Object 문서를 편집한다.
Object Resources는 Map/Character 앵커별 저장 상태와 Physical Resources 폴더를 보여 준다. 모델과 DDS는
Effect/Map/Deploy/Character 실제 Resources-relative 경로로 선택하며 파일을 상태별로 복제하지 않는다.
원본 Animation Resources는 기존 WModel metadata에서 클립을 읽는다. Create Object → 부모의 Assign Model →
Create Motion → 자식 선택 → 원본 클립 선택 → Append Clip → Save로 필요한 모션만 저장한다. 부모 선택은
공통 설정과 연결 모션의 Transform/Animation/Effect overview, 자식 선택은 해당 Detail과 편집 Sequencer를 표시한다. 여러 클립은 같은
Sequencer에서 순서대로 재생하며, 원본 클립 목록 전체를 저장 패턴으로 자동 복제하지 않는다.
정본은 `Data/Maps/Authoring/LV_LUT_MIDNIGHTC_ED/LV_LUT_MIDNIGHTC_ED.worldsequences.json`
formatVersion 3이다. `Save` 하나로 source를 원자 저장하고 기존 Map publisher의 `-Scope WorldSequences`를 비동기로 실행해 runtime을 배포한다. 별도 Publish 버튼은 없다.
기존 v1/v2 읽기와 커튼·룰렛의 placement/sequence ID를 유지한다.
`objectResources`는 CModel 모델·diffuse·기본 scale·기본 `anchorKind`(WORLD/PLAYER) 또는 기존 sequence alias를,
template은 Transform/animation 상태·수명·속도/가속도/자전/공전·생성 개수/간격/분산을 소유한다.
파생 모델의 원본 재질은 Object Detail의 `Material Source Model` → `Apply Material Source`로 연결한다.
실제 source catalog와 target slot 검증을 통과한 ID만 저장하며, 모델 변경 때도 같은 호환성을 확인한다.
native mask·roughness·IBL/BRDF 입력과 실패 보존 계약은 `.md/TEAM/AREA_DATA_LAYER_GUIDE.md`를 따른다.
`objectMotion`의 optional `emissions`는 seed 분산 대신 저작한 사본 목록이다. 행마다
`positionOffset`·`yawDegrees`·`startDelayMs`를 가지며 행 yaw가 로컬 이동과 공전을 함께 돌린다.
행이 있으면 `count`는 행 수와 같고 `intervalMs`·`spreadDegrees`는 0이며, 최대 지연은 Lifetime보다 작아야 한다.
행이 없으면 기존 seed emitter와 동일하다. Object Detail의 `Authored Emissions` 표와
`Distribute on Ring`이 이 목록을 편집하고, `Distribute on Ring`은 저장 위치를 중심으로
`revolutionOffset` 반경의 원을 만든다. Composition Collider는 optional `worldEmissionIndex`로
따라갈 행을 고르며 projector가 그 값을 기존 Server baseline에 굽는다. protocol과 Server 계약은 그대로다.
WORLD/PLAYER anchor의 표현은 기존 `CWorldSequencePlayer`가 Prototype/Clone/Layer로 샘플링한다.
Create의 Map/Character 선택과 Resource Anchor 변경을 새 상태와 연결 상태에 반영한다.
기존 v3에서 resource anchor가 없으면 Map으로 읽고 기존 instance anchor는 보존한다. 배치 alias는 Map 전용이다.
`Preview at Character`는 현재 캐릭터 앞에서 미리 보며 저장 Map 좌표를 바꾸지 않는다.
끄면 저장 위치에서 재생한다. Sequencer 상태에 생성 개수·첫 위치·실패 이유를 표시한다.
Action Workbench → Resources → World는 Object Tool의 부모 Object를 한 번씩 표시한다. 부모의
`defaultMotionInstanceId`를 초기 상태로 Append하며 Box Detail에 연결 상태·clip과 개별 Transform을 표시한다.
Map 모델 Object는 Append 때 현재 캐릭터 앞 위치를 절대 좌표로 저장하고 이후 따라가지 않는다.
같은 Object도 WORLD occurrence ID마다 독립 위치·회전·크기를 가진다. 카드와 조커를 Append하면
해당 Pattern의 배치된 Object들을 정지된 첫 pose로 함께 Preview하고 Transform 변경을 반영한다.
Composition의 모든 Save는 전체 편집본을 원자 저장한다. Boss Pattern 아래의 `Publish All Patterns`가
선택·Gate·Model View 필터와 관계없이 저장된 전체 Parent/Bundle/Pattern 트리를 F1에 게시한다.
같은 게시 작업은 F1에서 저장한 쿠크 World의 보스 위치·방향도 기존 World publisher로 배포한다.
패턴·쿠크 World·Gameplay balance 중 뒤 단계가 실패하면 이전 출력과 receipt를 함께 복구한다.
개별 PRODUCT 선택은 필요하지 않다. 실행 가능한 항목은 기존 Product 경로로 배포하고, 미완성 항목은
F1의 같은 계층에 재생 불가 사유와 함께 남긴다. Save와 Publish의 상세 계약은 팀 Animation 사용서를 따른다.
쿠크 Pattern/Logic의 새 source revision은 다음 Complete Play에서 Server가 게시 파일과 scope를
검증해 승인한 뒤 적용한다. 진행 중 run/Restart는 원래 Pattern·Logic·body binding을 유지한다.
쿠크 재승인은 게시된 쿠크 행과 현재 Server의 검증된 나머지 행을 합쳐 기존 parser로 검사한다.
별도로 게시된 balance가 디스크에 있어도 쿠크 재생을 막거나 현재 balance를 바꾸지 않는다.
World placement와 다른 gameplay balance 자체를 적용하려면 Server를 재시작한다. 파일 게시 성공만으로
Server 재생 승인 완료를 표시하지 않는다.

Kouku의 `Complete Play - Sequences + Pattern Flow`와 Sequence `Complete Play`는
`C2S_DEBUG_KOUKUSAYDON_RAID_REQUEST` START/STOP·READY/FAILED와 `S2C_KOUKUSAYDON_RAID_STATE`를 사용한다.
Release는 게시된 입장 collider의 Sequence ID를 같은 준비 경로로 전달한다. Debug START/STOP 명령과
제품 진입은 구분하며, READY/FAILED와 Server 시각 presentation 소비는 두 빌드가 공유한다.
Server는 저장 Action·Sequence revision, 관문 Flow, 시작 1~4인 roster를 고정하고 PREPARING을 전송한다.
각 참가자는 정확한 revision의 문서를 검증·미리 읽어 READY/FAILED를 회신한다. 전원 READY 이후에만
공통 30Hz 시작 tick을 확정하고 입장 Sequence·슬롯 도착·기존 audition Flow를 실행한다.
준비 중에는 위치·보스 상태를 변경하지 않으며, FAILED·20분 timeout·owner STOP은 기존 상태를 보존한다. 입장 종료 전에는 전투 배우를 생성하지 않는다.
카드미로 완료를 기다려 다음 Flow 항목을 시작한다. 주 보스가 실제 사망하면 기존 클리어·MVP·던전입장
UI에 결과를 표시하고 `WAIT_GATE`에서 기다린다. 시간 경과로 관문을 전환하지 않는다. 시작 roster 전원의
관문 입장 승인을 받아야 다음 Sequence를 재생하며, 거절·투표 timeout은 현재 관문을 유지한다.
재시작 승인도 같은 관문의 입장 Sequence를 거친다. 2관문 승인 뒤에는 3관문 입장 Sequence를 재생한다.
3관문 최초 Sequence 종료는 판자 도착 위치에서 기다리며, 공대장이 진입 오라에 Server 기준
10초 연속 머물면 확인·수락 창 없이 Server가 기존 입장 검증을 거쳐 전원을 전투 위치로 이동시킨다.
일반 Play 후 또는 ImGui의 `3관문 입장 전 공간` 이동 후에도 같은 자동 집결 입장을 사용한다.
시작 공간과 판자 공간에서는 `m12_ready_terrace_2ndcircus` BGM을 재생하고, 시퀀스 시작·공간 이탈·전투 입장에서 종료한다.
일반 Play가 종료되면 실제 위치를 다시 확인해 대기 BGM을 재생한다. 마지막 관문 클리어는 기존 EXIT·재시작 UI를 유지한다.
Client는 저장 Sequence의 정확한 ID/revision을 유지하며 복제된 시각으로 기존 presentation을 샘플링한다.
늦은 입장은 현재 시각과 GateProgress의 관문·클리어·진행 중 투표 상태를 초기 동기화로 받는다.
시작 roster의 도착 슬롯이나 투표 권한에는 추가되지 않으며, 시작 참가자 퇴장은
실행을 중단한다. protocol 96 계약은 양쪽 실행 파일을 함께 갱신·재시작한다. 서로 다른 protocol peer는 입장 시 거절한다. 이후 저장 Action·Sequence만
재게시하면 다음 START가 새 Product를 검증하며, Client의 Reload와 사용자 화면 확인은 별도 단계다.
자세한 권위 경계는 팀 인터페이스 사용서의 `입장 Sequence와 열린 아레나 전투 연결`을 따른다.

box `durationMs`와 optional
placement TRS는 protocol 69 WORLD cue로 전달한다. 정상 완료는 `FINISH_OWNER`로 이미 시작한
재생의 저작 수명을 보존하고, Stop/실패는 `STOP_OWNER`로 즉시 정리한다. 양쪽 실행 파일 갱신 후 Server와 Client를 재시작한다.
여러 카드의 접촉은 Composition `TRIGGER / OBJECT_CONTACT`와 `PLAY_CONTACT_WORLD_OBJECT_MOTION` Result로 연결한다. 대상은 저장 Motion ID가 아니라 같은 Pattern의 WORLD occurrence 목록이며 실제 맞은 카드별로 반응한다. 전체 조커찾기 제한시간은 `DURATION / EXTERNAL_SIGNAL`과 접촉 Result의 `COMPLETE_LOGIC_WINDOW`로 분리한다. Collider의 `BOSS → WEAPON → Bone`에서 실제 망치 Bone을 선택하며, Product publish가 기존 WModel에서 서버용 Bone 궤적을 계산한다. 자세한 저작 순서는 `.md/TEAM/ANIMATION_TOOL_OWNER_HANDOFF.md` 17.7을 따른다.

자식 Motion의 On Complete에서 반복·마지막 자세·다음 모션을 저장한다. `OBJECT_OVERLAP`과
Result `PLAY_WORLD_OBJECT_MOTION`은 Server가 Collider와 저작 target 원의 접촉을 확정한 뒤
같은 카드 객체에 저장 Motion ID를 적용한다. target WORLD를 먼저 배치하고 판정 창 동안 유지해야 한다.
저장·수명 제한은 팀 Area 가이드를 따른다. Client/UI 실행과 화면 판정은 사용자가 한다.

F1의 카메라 편집 패널은 제거했다. 해당 위치의 `Open Balance Test` 버튼은 Debug에서
`Balance Test` 독립 창을 연다. F6의 follow/free 전환과 실제 카메라 runtime은 유지한다.

맵별 정본은 `Data/Camera/{CharacterSelect,Bern,Valtan,KoukuSaydon}.camera.json`이며 별도 publish 없이
Level이 저장 profile을 읽는다. JSON과 엔진 입력은 수직 `fovYDegrees`이며 수평각은 16:9 기준으로 환산한다.
위치·회전·focus·follow 응답도 같은 profile을 소비한다. optional `characterSizeMultiplier`는 기존 catalog
presentation scale에 곱하는 0.25~4배 표현 크기이며 생략 시 1이다. 몸·장비·본 부착의 같은 root에
적용하고 Server 충돌·공격 범위는 변경하지 않는다. 저장본 변경은 재입장 때 확인한다.
Bern의 optional `shipFog`는 배 탑승 중에만 적용되는 런타임 안개 일시 적용이다. 배 카메라가
20m로 물러나 있고 Bern 안개는 `sourceExponential` 분기에서 `startDistance`(16m)를 넘는
카메라~픽셀 거리에 비례해 쌓이므로, 16m 맵 카메라에서 보이지 않던 안개가 화면을 덮는다.
`disable`이 true면 탑승 중 안개를 끄고, false면 `densityScale`·`startDistanceMeters`·
`maximumOpacity`(-1은 scene 값 유지)로 옅게만 남긴다. 블록을 생략하면 끄는 동작이 기본이다.
`CMainApp`이 기존 `Apply_CameraEnvironment` transient 경로로 제출하므로 하차·Level 이탈·
카메라 구역 전환에서 원래 scene 안개를 그대로 복원하며, 팀장 정본인
`Data/Rendering/**`과 게시본은 수정하지 않는다.

공통 source 기준은 수평50도/16m, Valtan은55도/18m다. Kouku의 `useSourceCameraRegions=true`는
공통16m와 원본 entrance volume 내부19m를 구분한다. 1관문 전장은 이19m volume 밖이다.
필드가 없는 기존 JSON은 manual pose를 유지하며 구역 이동은 authored JSON을 덮지 않는다.
Bern의 현재 저장값은 사용자 비교 결과에 따라55도/16m이며 source 기준50도와 구분한다.
이 계약은 원본 최종 framing 일치 확인과 별도이며 마리오·카드미로·컷신의 개별 카메라와
기존 presentation priority를 유지한다.

MapCatalog의 optional `sourceLights`/`lights` pair는 Area별 light presentation 계약이다.
source는 `Data/Maps/Authoring/<AreaId>/<AreaId>.maplights.json`, runtime은
`Client/Bin/DataFiles/Map/<AreaId>.maplights.json`이며 둘 중 하나만 선언할 수 없다.
쿠크 Area의 formatVersion 2는 Directional/Point/Spot, 이름·enabled·위치·회전·cone·색·밝기를 저장하며 빈 목록도 허용한다.
Valtan의 imported v1 22개는 읽기 전용으로 유지한다. F1 Tools → Rendering Workbench는 왼쪽 Light Resources,
아래 Light Sequencer, 오른쪽 Light Detail과 Rendering Workbench의 독립 창을 연다. Light Resources의
Create Light / All Lights는 Map Profile, Scene Profile, Anchor Light 용도로 나뉘고, Anchor Light 아래에
Map/Character/Boss가 있다. Directional/Point/Spot은 별도의 광원 종류다.
신규 조명은 Create의 Light name을 입력해 만든다. Map Profile은 Area 상시 배치,
Anchor Light의 Map(fixed world)은 패턴 box 수명 동안의 고정 월드 광원이다. MAP preview도 저장 좌표를 그대로 쓰며,
플레이어 위치 복사는 명시적인 Place above player (+8m) 버튼으로만 한다. Default Directional Light는 선택 Level
base profile의 기존 광원을 편집·저장하며 maplights에 복제하지 않는다. Light Sequencer는 선택 항목을
Play/Pause/Seek/Stop하고 Scene/Map의 임시 preview를 종료 시 복구한다. 품질 패널은 Level별 FXAA/SSAO 등을 저장한다.
Rendering Workbench의 기본 탭은 `Restoration` (복원 시연)이다. 기본 재질(근사) → 원본 재질 → 환경광·baked
조명 → 그림자·공간 효과 → Tone·LUT → 현재 설정을 버튼 또는 이전/다음으로 비교한다.
현재 WModel·텍스처를 유지하며 과거 EXE를 재현하지 않는다. 단계는 시작 때의 실효 값을 기준으로
복원하므로 원래 OFF인 FXAA 등은 켜지지 않는다. `원래 화면으로 복귀`는 저장 없이 세션을 끝낸다.
`Technique A/B`는 기법 선택 → 비교 준비 → A/B 전환, `Measure / Analyze`는 수치·반복·sweep·사전·픽셀 진단,
`Saved Settings`는 저작 품질과 Save/Publish를 제공한다. 시연 중에는 저작 변경이 잠긴다.
`Technique A/B`의 첫 영역은 현재 연결된 원본 재질·PBR 간접광·RNM/SH·환경 반사·Source tone/LUT의
성분별 비교다. 시작 화면과 현재 입력을 기준으로 한 필드씩 비교하며 원본이 없는 값을 생성하지 않는다.
`추가 품질 실험 (원본 복구와 별도)`는 기본 접힘이며 texture mip, 자체 Horizon AO,
SSGI/SSR와 반사 교차 보정·roughness 필터의 통합/개별 후보를 제공한다. 새 기법은 기본OFF이고
명시적인 A/B 선택에서만 session preview로 적용한다. 열기·기준 선택은 적용하지 않으며
종료/닫기는 원래 설정으로 복원한다. 이 비교는 authored/runtime JSON·Resources를 저장하거나 게시하지 않는다.
Debug Rendering Workbench의 `최적화 A/B`와 Release F1의 `Optimization Benchmark`는 같은12개 runtime 비교를 제공한다.
프러스텀·occlusion·거리·mesh LOD·맵 instancing·동일 모델/재질 병합·RNM lighting bank·정적 shadow cache·
NPC pose sample 재사용·particle root inverse 재사용·맵 worker·particle worker를 각각 A OFF/B ON으로 비교한다.
전제 기능이 OFF이거나 표본에서 대상0이면 효과를 입증했다고 표시하지 않는다. 맵 worker 기본OFF는 유지한다.
`ABBA 측정`은 고정 카메라에서 warmup 뒤 A1/B1/B2/A2를 수집하고 마지막에 이전 A/B 화면으로 돌아온다.
측정 종료와 세션 종료는 다르며 `원래 화면으로 복귀`로 시작 전 설정을 복원한다. 기본은 창 숨김도 복원한다.
`영상 촬영: F1로 숨겨도 최적화 A/B 화면 유지`를 명시적으로 켠 세션만 숨긴 채 preview를 유지한다.
취소·장면/region/Video 변경·종료는 계속 복원한다. Release F7 Profiler는 Capture·JSON 저장을 지원하며 저작 창은 비활성이다. 노란 FPS overlay는 공통 표시 계약을 따른다.
각 단계의 기존 Profiler raw JSON을 최대64MiB로 따로 저장하고 결과 JSON의 measurement ID·frame range·
rawEvidence.path에 연결한다. 원본 저장이 끝난 뒤 다음 warmup을 시작한다. 전체counter·CPU work ledger·IA/VS,
CPU/GPU 분포·유효/누락 GPU 표본과 build·device·viewport·옵션 조건을 함께 기록한다. 중첩 scope는 합산하지 않는다.
자동 비교는 움직이는 컷신의 결정적 replay가 아니다. 정지 cache의 비용과 이동 중 계산 비용도 구분한다.
32m 분할·material 정렬·geometry/atlas bake·LOD 생성 하한·파생 cache는 맵 준비 단계이며 즉시 toggle하지 않는다.
Debug↔Release·D3D debug device는 별도 실행이 필요하다. 프로세스 재시작만으로 OS 파일 cache가 cold가 되지는 않는다.
이 실험은 Data/Resources/저장 rendering options를 변경하지 않는다.
Rendering Workbench → Measure / Analyze → 고급의 Rendering restoration은 Bern/Character Select/Valtan/Kouku의
`Before` / `Restored source profile` / `Return to entry` 비교를 제공한다. 기존 설정은 before profile에
보존하고 네 맵의 base profile에는 원본 후처리 입력을 연결한다. 도구를 닫으면 같은 Level에서
도구가 여전히 소유한 preview만 복귀한다. 외부 scene 전환·Runtime Reload는 새 소유자의 상태를 유지한다.
쿠크의 `Kouku area profile`은 시작 지점·1/2/3관문 원본 기준과 카드미로 저장 기준을 현재 시점에서
비교한다. 고정된 지역 look만 적용하며 플레이어·카메라·Server 관문이나 map light 배치를 이동하지 않는다.
Workbench의 세션 실험은 현재 실효 품질을 A로 보관하고 B의 단일 변수 또는 본질 기준을
임시 적용한다. 저장 profile·Video·region·source 입력은 유지하며, 실험 도중 기존 저작 품질과
Light 창 편집은 잠근다. 실험 종료·도구 닫힘·scene/region/Video owner 변경은 세션을 해제한다.
실효 설정 해석 뒤의 whitelist 필드만 overlay하고 마지막으로 소유한 필드만 복원한다.
자동 A/B는 warmup·AB/BA 반복·유효 GPU 결과 대기를 포함하며 수치 sweep도 같은 수집 경로를 쓴다.
run의 조건이 바뀌거나 결과가 불완전하면 이를 표시하고 유효한 단일변수 이득으로 판정하지 않는다.
결과는 `Client/Bin/BenchmarkCaptures`의 JSON에 저장하며 CPU·프레임 간격·GPU 분포와 draw·mesh·패스
작업량을 함께 비교한다. GPU Gems 기법 사전은 원리·현재 지원·변수·비용·공식 자료를 한국어로 제공한다.
기법 사전에서 지원 recipe를 선택해 현재 A 보관과 B 준비로 바로 연결할 수 있다. Character Select의
굴곡 음영은 SSAO, 표면 요철은 normal 강도, baked 명암은 RNM으로 비교한다. 원본 PBR 간접광과
원본 후처리(tone·grading 묶음)는 각각 독립된 세션 스위치이며 후처리 OFF는 기존 fallback이다.
원본 간접광 ON에서는 cube diffuse 추가 근사를 사용하지 않는다. 지원되지 않는 GTAO·Planar·
Volumetric과 backend/SDK 필요 항목에는 실제로 동작하는 옵션인 것처럼 스위치를 제공하지 않는다.
실험 레시피는 한 필드의 A/B와 sweep 준비를 명시적으로 적용한다. 필요한 기능이 꺼져 있으면
먼저 표시하고 다른 옵션을 자동으로 켜지 않는다. 비교 제외 사유는 이름 있는 조건의 이전/이후 값으로 읽는다.
기본 OFF 패스의 샘플 수를 비교하려면 B에서 ON → `현재 B를 새 A 기준으로 채택` → sample recipe를
사용한다. 새 기준은 이전 experiment와 분리되고 종료하면 채택 전의 원래 장면으로 복원한다.
세션 변수에는 실험용 SSGI·SSR의 활성/강도/거리/샘플 수가 포함된다. 둘 다 기본 OFF이며
MapPBR G-buffer(marker3)만 수신한다. SSGI는 화면의 HDR 간접 diffuse 기여, SSR은 화면의
반사 기여를 더한다. 기존 baked GI·IBL을 보존하는 가산 실험으로 에너지 보존형 교체가 아니다.
시간 누적·노이즈 제거·화면 밖 추적·Lumen Surface Cache·DXR ray tracing은 제공하지 않는다.
불투명 합성 후 전용 shader가 기존 ping-pong target에 계산하고 성공 후 HDR·Bloom에 반영한다.
Profiler의 `Render.SSGI`, `Render.SSR`, `Render.ScreenSpaceLighting.Copy`로 계산과 복사를 비교한다.
실험값은 현재 profile JSON에 저장하지 않으며 종료 시 소유권을 확인해 원래 세션값으로 복구한다.
실제 SSAO sample4/8/12와 PCF radius0/1/2(1/9/25개 위치)는 session 품질 변수이며 기본12/1을
유지한다. dynamic baked PCF는 위치당 두 depth를 읽는다. 이 두 필드는 현재 rendering profile
JSON의 저장 옵션이 아니며 Lumen·DXR·Nanite 등 미구현 renderer와 구분한다.
`RenderingProfiles.json`의 quality에는 optional `colorAdjustment`(bloomTint RGBA, desaturation)가 있고,
환경 영역에는 optional priority와 postProcess(bloomThreshold, bloomIntensity, bloomTint, desaturation)가 있다.
optional `qualityOverride`는 기존 quality와 같은 전체 구조를 가지며 해당 영역의 품질 기준을 고정한다.
영역 품질 → 활성 scene multiplier와 사용자 video 설정 → 영역 postProcess 순서로 적용하고, 이탈 시
활성 scene의 실효 품질로 복귀한다. optional `specularColor`는 RGB 0~64/A 0~1이며 생략하면
scene의 specular를 상속한다. 진입·이탈 시 diffuse/ambient와 함께 블렌딩한다. 생략 시 기존 출력과 같다. quality 및 region postProcess의 optional `sourcePostProcess`는
UE3 customizable toneScale/range/toe와 highlights/midtones/shadows/colorize/desaturation,
Resources 상대 `colorGradingLut`를 저장한다. LUT는256×16,16³ linear8bit texture이며 빈 경로는
neutral 입력이다. 원본 순서로 GPU LUT를 생성하고 source tone/lookup을 적용한다. 해당 블록이
없으면 기존 Hable 경로를 사용한다. 이 계약은 DOF·빛줄기·환경 이펙트까지 복원하는 뜻이 아니다.
`Publish-RenderingProfiles.ps1 -Mode Publish`가 strict 검증 후 runtime을 배포한다.
Character/Boss 재사용 조명은 `Data/Rendering/Authored/LightResources.json`을 저장하고
`Tools/RenderingPipeline/Publish-LightResources.ps1 -Mode Publish`로 `Client/Bin/DataFiles/Rendering/LightResources.runtime.json`에 배포한다.
쿠크 Action Workbench의 Light 탭은 이 리소스와 같은 Area의 v2 map light ID를 참조해 lifetime과 Map/Character/Boss anchor를 배치한다.
패턴의 Character 조명은 같은 방의 Server snapshot에 존재하는 캐릭터마다 적용한다. Scene Profile의 optional
displayName은 표시 이름이고 기존 profileId는 저장·참조 ID로 유지한다. 씬프로필_암전과 스포트라이트_캐릭터/세이튼은
진짜 세이튼 찾기·댄스타임·룰렛의 Scene Profile/Light box로 배치한다.
Level base profile의 `qualityOverride`는 패턴 Scene Profile 전환 중에도 해당 Level의 품질 정본으로 유지한다.
`Publish-MapAuthoring.ps1`이 visual placement와 같은 transaction으로 strict validate/publish하고,
MapTool은 source를, 제품 Level은 runtime을 기존 `CPresentation_Manager` transient light 경로로 제출한다.
Valtan은 이 pair를 필수로 선언하며 누락·손상 시 이전 editor Area 보존 또는 제품 Level 진입 실패로
fail-closed한다. 이 레이어는 Client 표현 전용이고 Server gameplay light/collision 계약이 아니다.
현재 Valtan 문서는 SL04 source-instance-exact PointLight 22개를 소유한다. 높이 기준 상단 5개와 중·하단
17개로 구분하지만, 이를 특정 철탑 station에 묶는 것은 geometry와 위치를 대조한 inference이지
source가 직접 제공한 parent/slot 관계가 아니다. 위치·색·반경·밝기는 source instance 값이고,
falloff `2`는 source 행에 직렬화되지 않아 current-revision class default에서 가져온 inference다.
PointLight는 주변 조명만 만들며 원작 화면의 visible
fire/sprite와 발광 slot surface는 별도 미복구 표현이다.

Valtan의 `World Destruction` 모드에는 제품 Server와 분리된 `Destruction Model View`가 있다.
`Data/Maps/Authoring/LV_LUT_HEARTRB_ED/LV_LUT_HEARTRB_ED.destructionsimulation.json` format v2의
stable debris element를 기존 `CDeployPropRuntime -> CDeployPropObject -> CModel` world instance에
연결한다. element의 source placement 하나만 Wall Mesh Emitter이고 runtime이 stable fragment 12개를
파생해 각각 CModel proxy와 PhysX actor로 재생한다. 같은 벽을 중복 표시하는 placement는
`suppressionAliasPlacementIds`에 stable ID로 저장하며 debris를 추가 생성하지 않는다. All Fragments/Solo
Emitter/Solo Fragment, play/pause/restart, 1/60 single-step과 reset 후 고정-step seek를 제공한다.
direction과 speed는 초기 linear velocity로 변환되고 gravity scale/lifetime/trigger는 authoring policy다.
activation부터 fragment lifetime 만료 뒤까지 source와 suppression alias는 숨겨 두고 Reset/Clear에서
이전 상태를 복원한다. fragment model/state/life/pose/velocity는 read-only runtime sample이다. format v1은
자동 추측 변환 없이 fail-closed하며 MapTool에서 v2로 다시 authoring해야 한다.
이 파일은 제품 publisher 입력이 아니며 `Gameplay.world.json kind=destroyable`의 Server admission,
동적 navigation/collision과 Shared replication은 계속 fail-closed다.
맵 담당자의 실제 실행·확장 절차는 `.md/TEAM/MAP_DESTRUCTION_PHYSX_HANDOFF.md`를 따른다.

### UI 레이아웃 authoring과 제품 런타임 전환

`CHUDLayoutTool`은 F1 Developer Tools에서 사용하는 ImGui authoring 도구다. ImGui 화면을
제품 UI 이미지로 캡처하는 도구가 아니라, 실제 UI 이미지의 배치 계약을 작성하는 도구다.

| 문서 | asset domain | 용도 |
|---|---|---|
| `Data/UI/HUD/HUD_Layout.json` | `UI/HUD/` | class별 전투 HUD |
| `Data/UI/ScreenUI/ScreenUI.json` | `UI/ScreenUI/` | 공용 화면 UI |

현재 JSON은 `lostark.ui-layout` format version 1이며 reference resolution은 1280×720이다.
`slot.id`, owner class, type, rect, rotation, layer 순서, normal/hover image, tint, additive,
flip, shine, frame animation을 저장한다. `CHUDLayoutTool`은 `Resources/UI`를 palette로 읽어
drag/drop, 이동, 크기, 회전, layer/z-order, hover preview와 JSON save/load를 제공한다.
asset path는 반드시 `UI/...` Resources-relative ID이며 `CRuntimeAssetRoot::Resolve()`로
해석한다.

제품 전환 규칙은 다음과 같다.

1. UI 담당자는 이미지를 `Resources/UI/<Domain>/...`에 준비하고 ImGui tool에서 slot/layer에
   연결한다. Git에는 `Data/UI` JSON을 두고, 실제 이미지 payload인 `Client/Bin/Resources`는
   팀장이 관리하는 runtime 입력으로 유지한다. 별도 immutable pack/lock/manifest를 완료 조건으로 만들지 않는다.
2. `slot.id`가 저장·runtime widget identity다. pointer, vector index, ImGui label은 ID가 아니다.
3. 제품 runtime loader는 JSON을 한 번 `parse -> validate -> stage -> commit`하고 `CUIObject`
   계열 image widget을 만든다. 매 프레임 JSON이나 이미지를 다시 읽지 않는다.
4. 제품 UI click은 world `CPicking`이 아니라 reference resolution으로 보정한 mouse 좌표와
   transformed slot rect의 screen-space hit test다. 앞쪽 draw order의 visible/enabled widget
   하나만 소비하고 그 프레임의 gameplay mouse command를 차단한다.
5. display-only HUD의 기본 hit test는 `none`이다. 버튼이 필요하면 layout schema version과
   함께 explicit interaction/command binding을 추가하고 stable command ID를 기존 typed
   command service에 매핑한다. JSON 문자열로 함수 이름을 실행하거나 UI에서 socket을 직접
   호출하지 않는다.
6. HP/resource/cooldown/boss 상태는 `CCombatHUDViewModel`에서 읽는다. UI가 Server 수치나
   판정을 자체 생성하지 않는다.

현재 제품 image widget은 `CUILayoutRuntime -> CUI_Sprite`가 만들고 입력은 `CUIInputRouter`가
처리한다. JSON reference 좌표를 유지하고 현재 physical viewport로 매번 투영하므로 기존 HUD,
창, keyframe animation과 Loading chrome도 창 크기 변경을 따른다. 폰트는 실제 출력 픽셀에
가까운 atlas를 선택한다. 원본 저해상도 이미지의 디테일을 새로 생성하는 기능은 아니다.

Debug F1의 `Health bar positions`는 쿠크 무력화와 별도로 `Valtan Stagger`와
`Valtan Armor Break PNG`의 머리 기준 X/Y와 가로·세로 배율을 조절한다. 각 `Show debug`는
살아 있는 발탄에 표시만 강제하고 Server 상태를 바꾸지 않는다. `Save positions and stagger size`와
`Reload saved positions and size`는 기존 `Data/UI/KoukuSaydon/KoukuHudModes.json`의
`healthBarPositions`를 사용한다. 발탄 전용 필드는 `valtanStaggerHeadOffsetX/Y`,
`valtanStaggerWidthScale/HeightScale`, `valtanArmorBreakOffsetX/Y`,
`valtanArmorBreakWidthScale/HeightScale`이며 각 축은 별도 key다. 최초 무력화 값은 현재
쿠크 값과 같고 이후 각각 저장한다. offset은 1280×720 기준 pixel, 배율은 원본 layout 기준이다.
Save는 최신 디스크의 다른 필드를 보존하고 같은 필드 충돌만 거절한다. 상세 계약은 팀 사용서를 따른다.

### ESC 해상도·창 모드·개인 설정

Client는 embedded manifest의 PerMonitorV2로 Windows DPI bitmap 확대를 방지한다.
ESC 환경설정의 해상도는 physical client pixel 크기이며 Windows의125%·150%를 추가 곱하지 않는다.
`창 모드`는 선택한 client 크기, `전체 화면`은 DXGI fullscreen mode, `전체 창 모드`는 현재
모니터 전체 크기를 쓴다. 전체 창 모드에서는 해상도 선택을 잠그고 기존 선택은 다른 모드용으로
보존한다. 현재 렌더 크기와 모니터 DPI를 같은 창 아래 표시한다. 창 이동·resize·최소화/복귀는
Win32 메시지에서 받아 렌더 전 경계에 반영한다.1280×720 상수는 초기/reference 용도이며
Engine backbuffer 크기의 정본은 실제 client rect다.

적용/확인은 `%LOCALAPPDATA%/LostArk/UserSettings.json`에 `display.width/height/mode`와
기존 설정 행 `values`를 저장한다. schema는 `lostark.user-settings`, formatVersion1이다.
창·렌더 적용 성공과 저장 전 외부 변경 재확인 뒤 임시 파일을 원자 교체하고 `.bak`를 보존한다.
실패하면 기존 display를 복구하며 파일 오류/동시 변경은 기존 파일을 덮어쓰지 않는다.
취소는 마지막 적용 후의 미저장 preview를 복원한다. 저장값은 다음 창 생성 전에 읽고,
지원되지 않는 저장 fullscreen은 windowed로 복구하여 설정 창에 다시 접근할 수 있게 한다.

DPI와 종횡비는 별개다. 같은16:9 해상도는 UI 배치 비율을 유지한다. 다른 종횡비는 기존
reference 좌표의 X/Y viewport 비율을 각각 적용하므로 자동 anchor 재배치나 letterbox를
보장하지 않는다. UI 이미지를125% 크기로 미리 확대 저장했다면 asset 자체의 품질은 별도로 확인한다.

환경설정 `텍스처 품질`의 최상/상/중/하는 모델 표면의 최소 mip을 0/1/2/3으로 제한한다.
일괄 설정에도 포함되며 선택 즉시 미리보기, 취소 복원, 적용/확인 저장과 재실행 후 복원을
같은 개인 설정 경로로 처리한다. 현재 scene/region 조명·후처리 정본 위에 개인 설정을 합성한다.
저장값이 없을 때와 해당 항목 초기화 시 기본값은 Debug와 Release 모두 `최상`이다.
기존에 명시 저장한 품질은 두 빌드 모두 우선하며 빌드 전환만으로 덮어쓰지 않는다.
맵·인스턴스·캐릭터·장비와 해당 SourceCharacter light pass에 적용하며 UI, LUT, BRDF/반사 lookup,
원본 이펙트 전용 sampler는 유지한다. 없는 mip은 생성하지 않으며 GPU 상주 텍스처 용량을 줄이는
streaming 기능은 아니다. mip 체인이 있는 재질로 최상/하를 비교한다.

### 새 GameObject 추가

1. `Client/Public`, `Client/Private`에 `CGameObject` 파생 클래스를 만든다.
2. `Initialize_Prototype`, `Initialize(void*)`, 갱신/렌더 가상 함수, `Clone`을 구현한다.
3. `CLoader::Ready_For_Level_*`에서 `CGameInstance::Get().Add_Prototype(레벨인덱스, TAG, T::Create(...))` 호출.
4. 대상 `CLevel::Initialize`에서 `Add_GameObject_to_Layer(원형레벨인덱스, TAG, 레이어레벨인덱스, 레이어태그)` 호출.
5. `Render()`에서 `Add_RenderObject(RENDERGROUP::NONBLEND, shared_from_this())` 호출.

### 새 Component 추가

1. Engine 쪽에 `CComponent`(또는 `CVIBuffer`) 파생 클래스를 만든다.
2. `Create()`는 `unique_ptr`, `Clone()`은 `shared_ptr<CPrototype>`를 반환한다.
3. `Add_Prototype`으로 등록하고, `CGameObject`의 템플릿 `Add_Component<T>()`로 붙인다.
4. **공개 헤더(`Engine/Public/`)를 건드렸다면 Engine 뒤 Client까지 정본 Product 빌드를 실행한다.** Client의 `PrepareEngineSdk`가 새 헤더를 반영한다. 공개 API 변경은 팀 전체에 영향을 주므로 반드시 공유한다.

## 주요 매크로 · 타입

| 매크로 / 타입 | 의미 |
|---|---|
| `NS_BEGIN(Engine)` / `NS_END` | `namespace Engine` 열기/닫기 |
| `DECLARE_SINGLETON(T)` | 복사 금지 + `static T& Get()` 정의 |
| `ENGINE_DLL` | `__declspec(dllexport/import)` 전환 |
| `FAILED_CHECK(hr)` | 실패 시 MessageBox 후 `E_FAIL` 반환 |
| `NULL_CHECK(_ptr)` 계열 | 널 검사 후 반환(메시지 버전 포함) |
| `MSG_BOX("msg")` | `MessageBox` 래퍼 |
| `ETOI` / `ETOUI` | enum → `int32_t` / `uint32_t` 캐스팅 |
| `f32_t` / `f64_t` / `bool_t` | `float` / `double` / `bool` |
| `char_t` / `tchar_t` / `wstring_t` | `char` / `wchar_t` / `wstring` |
| `float2_t` ~ `float4_t`, `float4x4_t` | `XMFLOAT2`~`XMFLOAT4`, `XMFLOAT4X4` |
| `vector_t` / `fvector_t` | `XMVECTOR` / `FXMVECTOR` |
| `matrix_t` / `fmatrix_t` | `XMMATRIX` / `FXMMATRIX` |

## 명명 규칙

- 클래스: `C` 접두사 — `CGameObject`, `CTransform`
- 멤버: `m_` 접두사 — `m_pDevice`, `m_Components`
- 프로토타입 태그: `Add_Prototype` / `Clone_Prototype`에 넘기는 와이드 문자열 — 예 `TEXT("Prototype_GameObject_BackGround")`
- 컴포넌트 태그: `m_Components`의 키 — 예 `TEXT("Com_Transform")`
- 레이어 태그: 레이어 맵의 키 — 예 `TEXT("Layer_BackGround")`

## 리소스 경로 규칙

클라이언트 실행 파일 기준 상대 경로를 사용한다.

- 셰이더: `../Bin/ShaderFiles/Shader_*.hlsl`
- 프로젝트 데이터: `CProjectDataRoot::Resolve()`로 `Data/` 정본을 해석한다.
- 전투 수치: `Data/Balance/PlayerProfiles.json`, `PlayerSkills.json`, `DamageProfiles.json`, `BossProfiles.json`이 정본이다. two-step ground target의 optional 입력·preview 계약은 `PlayerSkillTargeting.json`이며 기존 skillId/maximumRange와 exact join한다. 명시 실행하는 `Publish-GameplayBalance.ps1`이 수치와 `SKILLTARGET` admission runtime bootstrap을 생성한다. texture ID와 tint는 Client-only이며 Server bootstrap에 넣지 않는다. 가디언나이트의 엠버레스 오브 게이지(identity 100, 적중 시 충전, 만충 시 Z 화신화, 화신 15초 고정 소진)·기운 구슬·소켓 잠금은 `Data/Balance/GuardianKnightEmber.json`이 skillId exact join으로 소유하며 같은 publisher가 `PLAYEREMBER`/`SKILLEMBER` 행으로 싣고 protocol 102 snapshot이 기운·잠금·상한을 복제한다. receipt 대상이 아니다.
- 아이템: `Data/Items/ItemCatalog.json`이 정본이다. 명시 실행하는 `Publish-ItemCatalog.ps1`이 `Server/Bin/DataFiles/Items/Items.bootstrap`을 생성하고 `CItemCatalog`이 이를 필수 로드한다. 아이템 정본·publisher·reader schema가 바뀌면 갱신한 bootstrap도 같은 PR에 포함한다. 현재 header version은7이며 ITEM은7열, 배틀 아이템 수치는 별도 BATTLEITEM 15열이다. ITEMVARIANT 4열은 template item ID·class·variant item ID를 연결하며 Server가 구매자 클래스에 맞는 아이템을 지급한다. BATTLEITEM 행은 효과 kind·skill ID·피해율·부위파괴·무력화·범위·지속/재사용 시간과 투사체 속도·곡선 높이·발사 높이·최대 무력화 분모를 소유한다. 회오리 수류탄은 HP 피해0과 최대 무력화의 ceil(max/3)을 적용한다. `Item bootstrap header is invalid`는 받은 bootstrap header와 실행한 Server reader의 version을 먼저 대조하고 해당 publisher로 복구한다. 생성물을 손으로 고치거나 Server가 authoring JSON을 직접 읽게 하지 않는다.
- Git 관리 대상 `Data` 파일은 `Framework.sln` 직속 `Data` 솔루션 폴더에서 물리 하위 폴더와 같은 트리로 보인다. `SolutionItems`는 저장소 루트의 실제 파일을 여는 상대 링크이며 runtime 복사나 두 번째 정본이 아니다. 이전 Client `96.DataFiles`/`None` 등록은 이 위치로 통합했다. 파일 추가·삭제 후 `python Tools/Build/data_solution.py`로 목록을 갱신하고 `--check`로 확인한다. 이 명령은 데이터 내용과 Client/Server `Bin/DataFiles` 게시본을 변경하지 않는다.
- 현재 밸런스 검증은 JSON publish 후 Server 재기동과 `dev.training.ground` smoke로 수행한다. 무중단 Hot Reload는 아직 활성화하지 않으며 revision과 Server tick-boundary commit 없이 Client만 재읽지 않는다. 상세 계약은 `.md/TEAM/BALANCE_TUNING_AND_HOT_RELOAD_CONTRACT.md`를 따른다.
- 서버 길찾기: `Data/Navigation`이 정본이다. MapTool bake Area는 `<AreaId>.navsource/.navpaint/.navblockers`, 단순 uniform Area는 `<AreaId>.navgrid.json`을 사용하며 `Publish-ServerNavigation.ps1`이 Client/Server runtime `.navgrid`와 Area별 최대 인접 높이차를 가진 `.navpolicy`를 결정적으로 생성한다. gameplay spawn/boss의 walkable cell·높이 정합성도 같은 publish에서 검사한다. `.navpaint` version 3의 optional height override는 resolved surface의 다층 bake 오선택을 교정하며 Server A*와 이동 적용 직전 guard가 `.navpolicy`를 소비한다. Client 제품 Loader도 같은 정책 값을 `CNavigation::Create_NavGrid`의 네 번째 인자로 전달하며 prototype/Clone과 Character 클릭 이동 예측의 `Get_MaxStepHeight()` 경로 요청이 이를 보존한다. 기존 명시적 raw/editor factory 호출의 기본값은 0.6이다. Area는 선택적으로 `Data/Navigation/<AreaId>.navregions`에 세부 영역 격자를 선언한다. 각 영역은 `<AreaId>.<regionId>` grid ID로 자기 `.navsource/.navpaint`와 런타임 `.navgrid/.navpolicy`를 갖고, Server는 질의의 첫 점을 담는 영역이 있으면 그 격자에서만 판정한다. 영역은 XZ 범위가 겹칠 수 있고, 겹치면 서로 다른 높이 층으로 본다. 겹친 XZ에서 양쪽 모두 걸을 수 있는 셀의 지면이 max(2m, 두 영역 step 정책 중 큰 값의 2배)보다 가까우면 publisher와 Server가 모두 거부한다. 통과한 층은 질의가 넘긴 높이 힌트(`startY`/`hintY`/`fromY`)에 가장 가까운 지면을 가진 영역이 답하고, 힌트가 없으면 매니페스트 순서로 첫 번째 걸을 수 있는 영역이 답하며, 층 사이는 걸어서 이어지지 않는다. 영역은 runtime blocker를 갖지 않으며, 매니페스트가 없으면 Area는 기본 격자 하나로 종전과 동일하게 동작한다.
- 런타임 리소스: `CRuntimeAssetRoot::Resolve("Character/..."|"Map/..."|...)`를 사용한다.
- 애니메이션 작성 데이터: `Data/Animation/Authored/<AssetId>/`
- 플레이어 스킬 히트 셰이프: `Data/Animation/HitShapes/<AssetId>.hitshapes.json`이 Server 판정 정본이다. `Tools/CharacterAnimationIntake/build_hitshapes.py`가 `.animevents` HIT 행과 skillbindings 체인에서 생성하고 `Publish-GameplayBalance.ps1`이 `SKILLHIT/SKILLSTAGEHIT` 행으로 publish한다. `areaType`은 원본 SkillEffect 의미 그대로 1=원/링, 2=전방 박스(원본 `AreaAngle`이 폭 cm → `width` m), 3=부채꼴(`angle` 도)이다. Server는 스킬당 damage rate를 sub-hit 수로 분할해 셰이프 안의 대상 전부에 적용하며, 셰이프가 없는 스킬만 `maximumRange` 원형 단일 판정을 유지한다. notify HIT가 없는 스킬은 `fill_animevents_hit_shapes.py`가 `PlayerSkills.json hitTimeMs` 위치에 skilltiming caster 셰이프 한 행을 합성한다. 원작이 투사체/장판으로 때리는 스킬은 `Data/Animation/Reference/<AssetId>/<AssetId>.projectiles`(원본 `XMLData/Projectile/<PK>.loa` 추출) → `Tools/CharacterAnimationIntake/fill_projectiles.py` → `Data/Animation/Authored/<AssetId>/<AssetId>.projectiles.json` → `build_hitshapes.py`의 skill/stage `projectiles[]`(v3) → `SKILLPROJ/SKILLSTAGEPROJ` 행으로 이어지며, Server `CPlayerSkillSystem`이 spawn 시각에 MISSILE(조준 방향 직진, 거리·수명 소멸, 접촉 히트는 대상당 1회)·FIXAREA(조준 지점, 최대 거리 clamp, 예약 시각 히트) 오브젝트를 만들어 caster 히트와 같은 damage rate를 sub-hit로 나눠 적용한다. Client는 Debug 와이어 예측만 그리고 판정하지 않는다.
- 애니메이션 추출 참조: `Data/Animation/Reference/<AssetId>/`; 0-row 컨테이너는 Tool 경로/파서 계약일 뿐 추출 완료 증거가 아니다.
- 맵 추출 기준본: `Data/Maps/Imported/<AreaId>/`; `.mapassets`, shard `.mapset`과 baseline placement를 소유한다.
- MapTool 작성본: `Data/Maps/Authoring/<AreaId>/`; visual placement와 optional point-light presentation source를 소유하며 publish 후에만 `Client/Bin/DataFiles/Map/` 런타임 입력이 된다.
- shard-set을 포함한 visual publish는 `Tools/MapPipeline/Publish-MapAuthoring.ps1`만 수행한다. `Imported` catalog와 `Authoring` placement를 읽어 catalog, 여러 shard placement, mapset, optional deploy pair, optional point-light presentation을 한 트랜잭션으로 교체하고 중간 실패 시 전부 rollback한다.

## 팀 작업 인터페이스

<!-- team-contract: vertical-slice-feature-owner; roles-are-not-file-permissions -->

역할 이름은 시작점과 권위 경계를 나타내며 파일 수정 권한을 제한하지 않는다. 기능 담당자는
요청된 동작이 실제로 실행되도록 필요한 Data, Shared, Server, Client와 UI를 한 수직
슬라이스로 연결한다. 예를 들어 Player/Input 담당자가 서버 권위 스킬을 추가한다면 Server 판정과
snapshot까지 직접 구현해야 하며, Server 담당 파일이라는 이유로 Client command만 남기지 않는다.
표의 금지 경계는 다른 폴더를 수정하지 말라는 뜻이 아니라 계층을 우회하지 말라는 뜻이다.

| 담당 | 읽는 계약 | 쓰는 계약 | 금지 경계 |
|---|---|---|---|
| UI | layout JSON, `CCombatHUDViewModel` | lobby/scene/gameplay command service | packet/snapshot 파싱, Character 직접 변경 |
| Character/Animation | transform·locomotion·action 의미, `CHARACTER_SPEC` | visual/presentation 결과 | DirectInput, socket, damage·cooldown 결정 |
| Map/Encounter | asset·actor catalog, navigation 계약 | visual placement, player spawn/NPC/boss placement | runtime NetEntityId, HP, phase, prototype tag 저장 |
| Server/Boss | world bootstrap, player truth, encounter profile, fixed tick | server state, snapshot, semantic action | model·clip·texture·camera·ImGui 참조 |
| Transport | byte/frame | `RoomCommand` enqueue, frame send | `GameRoom` 상태 직접 변경 |

- 로컬 입력의 현재 제품 경계는 `CPlayerController -> IPlayerCommandSink`다. Controller는 transport를 모르고 Character는 입력을 읽지 않는다.
- `ICharacterLogic::Update_Presentation`은 표현 전용이다. `Logic_*`에서 `Play_Skill`을 직접 호출하지 않는다.
- quick slot → skill ID는 `Data/Balance/PlayerSkills.json`의 `inputSlot`이 정본이고 `CPlayerSkillCatalog`가 파싱해 `CPlayerController`와 `CCombatHUDViewModel`이 함께 읽는다. Controller는 슬롯 이름과 물리 키만 알고 skill ID를 하드코딩하지 않으므로, 다른 class의 스킬을 JSON에 추가하면 코드 변경 없이 바인딩된다. 제출 경로는 `C2S_USE_SKILL -> GameRoom -> CPlayerSkillSystem -> S2C_WORLD_SNAPSHOT`이다. 새 스킬은 balance 정의, Shared/Server 계약과 presentation을 함께 연결해 활성화하고 로컬 우회 재생하지 않는다.
- UI는 `CCombatHUDViewModel`에서 server tick, HP/resource, action, cooldown end tick, boss HP/phase/action을 읽는다. UI가 cooldown이나 damage를 자체 판정하지 않는다.
- 현재 World Gameplay 제품 kind는 `playerSpawn`, `npc`, `boss`, 단일 `movePlayer`/`changeLevel`/`activateSpawnGroup`/`activateEncounter` action의 `triggerBox`, 정적 `collisionBox`다. NPC presentation은 `Data/Actors/NpcCatalog.json`의 `runtimeStatus=supported` archetype 70종, monster presentation은 Valtan 4 archetype을 지원한다. 수업용 Monster 구현은 포함하지 않는다.
- Area별 레이어 보유 현황과 생략 규칙은 `.md/TEAM/AREA_DATA_LAYER_GUIDE.md`가 정본이다. Debug Development MapTool에서 `triggerBox`, `collisionBox`, Valtan spawn anchor/group/wave를 저작하면 publisher가 bootstrap v5와 optional spawn bootstrap v2로 변환하고 Server가 player OBB 진입, swept 이동 차단, monster wave/AI/combat/despawn을 판정한다. `destroyable`, 파티 대기, 컷신, Area별 balance override는 아직 지원하지 않는다.

## 작업 방식 지침

### 1. 코딩 전에 생각한다
추측하지 않는다. 헷갈리는 부분을 숨기지 않는다. 트레이드오프를 드러낸다.

구현 전에:
- 전제를 명시한다. 확신이 없으면 묻는다.
- 해석이 여러 가지면 전부 제시한다. 혼자 골라 넘어가지 않는다.
- 더 단순한 방법이 있으면 말한다. 필요하면 반대 의견을 낸다.
- 불분명하면 멈춘다. 무엇이 불분명한지 이름 붙여 묻는다.

### 2. 단순함이 먼저다
문제를 푸는 최소한의 코드만 쓴다. 추측성 코드는 쓰지 않는다.

- 요청받지 않은 기능은 만들지 않는다.
- 한 번만 쓰는 코드에 추상화를 두지 않는다.
- 요청받지 않은 "유연성", "설정 가능성"을 넣지 않는다.
- 일어날 수 없는 상황에 대한 예외 처리를 넣지 않는다.
- 200줄을 썼는데 50줄로 될 일이면 다시 쓴다.
- "선임 개발자가 이걸 과하다고 할까?" 그렇다면 단순화한다.

### 3. 수술하듯 최소 변경 — 팀 작업에서 특히 중요
꼭 필요한 곳만 건드린다. 내가 만든 것만 치운다.

기존 코드를 수정할 때:
- 주변 코드, 주석, 서식을 임의로 "개선"하지 않는다.
- 고장나지 않은 것을 리팩터링하지 않는다.
- 내 취향과 달라도 주변 스타일에 맞춘다.
- 관련 없는 죽은 코드를 발견하면 알리기만 하고 지우지 않는다.
- **기능과 무관한 다른 레벨, 오브젝트, 공용 헤더는 손대지 않는다.** 반대로 기능 완성에 필요한
  Shared/Server/Client/Data 교차 수정은 생략하지 않으며, 변경 이유와 실행 검증을 같은 RESULT에 남긴다.
- 대량 변경(전체 서식 정리, 인코딩 변환, 파일 이동)은 merge 충돌을 만든다. 요청받은 경우에만 한다.

변경으로 고아가 생겼을 때:
- **내 변경 때문에** 안 쓰이게 된 include/변수/함수는 제거한다.
- 원래 있던 죽은 코드는 요청 없이 제거하지 않는다.
- 기준: 바뀐 모든 줄이 요청과 직접 연결되어야 한다.

### 4. 목표 기반 실행
성공 기준을 정의하고, 검증될 때까지 반복한다.

작업을 검증 가능한 목표로 바꾼다:
- "검증 추가" → "잘못된 입력에 대한 확인 절차를 만들고 통과시킨다"
- "버그 수정" → "재현 절차를 먼저 만들고, 그다음 고친다"
- "X 리팩터링" → "전후 동작이 같음을 확인한다"

다단계 작업은 짧은 계획을 먼저 밝힌다.
1. [단계] → 검증: [확인 방법]
2. [단계] → 검증: [확인 방법]

일상 작업은 변경 기능의 최소 컴파일과 실제 입력·저장·실행 확인을 중심으로 진행한다. 기존 자동화 진단은 사용자가 요청할 때 선택하고, 새 기능마다 하네스나 oracle을 자동으로 추가하지 않는다. 실행한 검사와 사용자의 아레나 관찰을 구분해서 기록하며 미실행 광역 진단을 완료·커밋 차단 조건으로 삼지 않는다.

## 프로젝트 고유 규칙

- 실시간 게임 엔진이다. 성능이 중요하다 — 갱신/렌더 루프에서 힙 할당을 피한다.
- `new`/`delete` 직접 사용 금지. 스마트 포인터, `ComPtr`, `Safe_Delete`/`Safe_Release`를 쓴다.
- 서브시스템 소유권이 헷갈리면 위 "서브시스템 소유권" 표를 본다.
- 기존 소스의 파일별 인코딩은 보존한다. 새 설명 주석은 주변의 영문 주석에 맞추지 않고 한국어로 작성하며, 함수·API·변수 이름은 실제 코드 이름을 유지한다. 저장소 전체가 하나의 인코딩이라는 가정을 금지한다.
- `Engine/Public/` 변경 후에는 Product runner로 Engine → Client 컴파일과 SDK 반영을 확인한다. 그 밖의 변경은 해당 기능에 필요한 최소 컴파일을 사용한다. 발견된 컴파일·링크 오류는 수정하고, 아직 하지 않은 실행 확인은 구분해 보고한다.

### 워터팡 AI와 효과 저작 진입

Debug 마하라카의 F1 `Waterpang AI Tool`에서 AI 수(0~20), 판단 tick, 이동 목표 갱신 tick,
스킬 간격 tick, 대상 거리, 이동·공격 확률, 넉백 거리·시간을 조절한다. tick은 30Hz다.
Refresh는 Server 적용값을 받고 Apply는 현재 방에 적용하며 Save + Apply는
Server 저장소의 `Data/AI/MaharakaWaterpangAI.json`까지 저장한다. revision 충돌·실패 시
현재 실행값과 편집 draft를 보존한다. Client가 정본 파일을 직접 쓰지 않는다.

NPC 외형 및 AI Tool 메시지는 protocol 127에서 도입됐다. 현재 Client와 Server는 통합 protocol 130으로 함께 빌드한다.
AI는 인간 4인과 별도인 Server-owned 최대20명이며, 실제 경기 시간은 도입 연출 후180초다.
종료 후 참가 인간은 같은 마하라카의 섬 바깥쪽으로 복귀해 탐험한다.
All Effects의 `World → 마하라카 → 워터팡`에서 중앙 장치와 Q/W/E/R 효과를 고른다.
원본 MK2 Att4 총구는 Q에 연결된다. 별도 변형 폴더에는 MK1 Att2와 MK2 Att3 총구를 보관한다.


### 콜로세움 경기 및 워터팡 섬 동행

콜로세움 매칭은 Debug/Release 모두 첫 대기자의 Server 10초 기한에 인간1~4명으로 시작한다.
Server가 입장 순서대로 양 팀과 자동 파티를 배정하고, 팀별 다섯 직업 용병 후보 중 부족한 인원을
모집해 팀당4명으로 완성한다. 인간1명 입장일 때만 인간 없는 상대 팀의 용병4명을 자동 선택한다.
2~4인 입장은 양쪽 모두 직접 고용한다. 양 팀 모집 완료 후 진입10초 → 도열8.6초 → 전투 준비10초 → ACTIVE120초 → 결과 순서를 Server tick으로 진행한다.
각 참가자의 실제HP는 발탄160줄 profile의 피해 기준HP에서20줄 분량이며 기존 스킬 피해량은 유지한다. 명시된 `damageReferenceHp`741285439를 사용하므로 발탄 본체의 실제 HP 증가와 무관하게 참가자 HP92660680을 유지한다. 별도 match 없는 직접 콜로세움 입장은 저작 미리보기이며 PvP가 활성화되지 않는다.

워터팡 섬과 콜로세움은 기존 닉네임·채팅·파티 UI를 사용한다. 베른의 섬 선착장 G와 섬 출구 G는
파티 전체 확인창을 열고 전원 동의 뒤 함께 이동한다. 물총 Q는 세 갈래, W는 수류탄식 착탄 폭발,
R은 단발이다. 워터팡 낙사는 시작 지면2m 아래에서 기존 점프대 생환을 처리한다.

현재 wire protocol132은 Client와 Server를 같이 갱신해야 한다. headless 회귀 명령은
`Server.exe --colosseum-match-contract-test`, `--colosseum-combat-contract-test`, `--maharaka-ai-contract-test`이며,
제품 화면·실제4인 조작은 사용자가 실행하여 확인한다. 에이전트가 Client/UI를 자율 실행하지 않는다.
