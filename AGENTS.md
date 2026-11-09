# AGENTS.md

LostArk 팀 저장소에서 사용하는 공통 작업 규칙이다.
프로젝트 구조와 빌드 설명은 `CLAUDE.md`를 따른다. 구현 계획서의 형식과 문체는
아래 `계획서 규칙`의 선택적 규칙 파일 탐색 순서로 결정한다.

## 작업 시작 시 읽을 문서

| 작업 | 추가로 읽을 문서 |
|---|---|
| 모든 세션(예외 없음) | `AGENTS.md`, `CLAUDE.md`, `.md/GB/gotchas.md`, 있으면 `.md/GB/gotchas.local.md`, `.md/TEAM/README.md`, 대응 `*_PLAN.md`와 `*_RESULT.md` |
| GB 프로젝트 이해·코드 학습·직접 구현 연습·기술소개서·면접 준비 | `.md/GB/프로젝트학습기준.md`와 그 문서에서 연결한 해당 기능의 최신 학습 기록. 배경과 학습 방식을 사용자에게 다시 설명하도록 요구하지 않는다. |
| Engine/Client C++ 구조·이름·주석·include·소유권 정리 | `.md/TEAM/LOSTARK_ENGINE_CONVENTIONS.md` |
| 빌드, Prototype/Clone, Level/Layer, Binary Asset, 리소스 배포 | `CLAUDE.md` |
| 계획서, 설계서, 구현 가이드 | 아래 `계획서 규칙`에서 발견한 첫 번째 규칙 파일 |
| G별 H/CPP/struct/변수 설명, 전체 코드 출력 원칙 | `.md/GB/계획서하네스규칙.local.md`가 있으면 먼저 읽고, 없으면 `.md/GB/local.md` |
| 기존 작업 재개 | `.md/GB/<MM-DD>/`의 대응 `*_PLAN.md`, `*_RESULT.md` |
| 렌더링·캐릭터/무기 재질·이펙트 복원 | `.md/GB/렌더링이펙트복원V2.md`의 현재 연결 범위·반복 결함·Resources 경계, `.md/TEAM/EFFECT_FAMILY_RUNTIME_ABI_RESTORATION_GUIDE.md`, 해당 문서에서 연결한 동일 carrier/증상의 기존 PLAN·RESULT |
| merge, pull, rebase, 충돌 해결 | `.md/GB/gotchas.md`, 있으면 `.md/GB/gotchas.local.md`, 영향받는 `*_PLAN.md`와 `*_RESULT.md` |
| 팀 담당 인터페이스, Area 데이터 레이어, 신규 팀원 인계 | `.md/TEAM/README.md`에서 현재 정본 순서대로 읽기 |
| LostArk 맵 에셋 검색, UModel 추출, ModelAssetConverter, MapTool 적용 | `.md/GB/07-29/2026-07-29_LOSTARK_MAP_ASSET_EXTRACTION_RUNTIME_RESULT.md` |
| 모든 오브젝트의 추출·변환·파생 모델·재질 적용 | `.md/GB/렌더링이펙트복원V2.md`의 오브젝트 재질·환경 입력 공통 절차, `Tools/ModelAssetConverter/README.md`, `.md/TEAM/AREA_DATA_LAYER_GUIDE.md`의 material source/binding 계약 |
| 맵 에셋이 생성됐지만 안 보임, diffuse 누락, 스케일 오류, 레거시 런타임 혼선 | `.md/GB/07-29/gotchas.md` |

### 2026-10-03까지 세션 시작 시 팀 LAN 자동 설정

2026-10-03 23:59 KST까지 이 저장소에서 시작하는 모든 에이전트 세션은 다른 작업보다 먼저
다음 명령을 실행한다. 사용자에게 IP를 다시 묻거나 `127.0.0.1`로 임의 복원하지 않는다.

```powershell
powershell -ExecutionPolicy Bypass -File Tools/Network/Sync-TeamLanEndpoint.ps1
```

`Tools/Network/TeamLanEndpoint.json`이 이 기간의 단일 endpoint 정본이다. 스크립트는 모든 PC의
Git 제외 `Client.vcxproj.user`를 기본적으로 `LOSTARK_SERVER_HOST=192.168.200.139`로 갱신한다.
사용자가 로컬 F5 테스트를 명시적으로 요청하면 `-EndpointMode Local`로 개인 선택을 저장한다.
이때 Client/Server는 `127.0.0.1:7777`을 사용하며 다음 기본 sync도 선택을 보존한다.
팀 접속 복귀는 `-EndpointMode Team`으로 명시한다. 공유 endpoint는 바꾸지 않고 연결 실패에
따른 자동 localhost fallback도 추가하지 않는다. 아래 LAN 주소 소유·방화벽 판정은 Team 모드 기준이다.
현재 endpoint 주소를 실제로 가진 PC만 `server-host`로 판정해 `Server.vcxproj.user`의
`--bind-address 0.0.0.0`과 TCP 7777 LocalSubnet 방화벽 규칙도 확인한다. 출력이
`server-host`이면 `Server + Client` profile, `client`이면 Client project가 VS 시작 대상이다.
이미 빌드·설치된 결과 확인은 대상 경로를 확인한 `Client (no build)`/Server 바로가기로 안내할 수 있다.
`F5`와 `Ctrl+F5` 모두 VS 설정에 따라 Build를 수행하므로 무빌드 실행으로 설명하지 않는다.
에이전트가 Client나 UI를 자율적으로 실행·조작하지 않는다.
관리자 권한이 있어야 방화벽 규칙을 추가할 수 있으면 그 사실을 즉시 보고한다.
현재 Server가 꺼져 있어 endpoint probe가 `not-listening`이어도 로컬 설정은 완료된 것이므로 작업을
막지 않는다. 만료 뒤에는 `-AllowExpired`로 조용히 우회하지 말고 endpoint 정본과 public 계약을
먼저 갱신한다.

## 정본 문서 역할과 일일 유지 관리

문서는 같은 내용을 복제하지 않고 다음 역할로 나눈다.

| 문서 | 정본 역할 | 갱신 시점 |
|---|---|---|
| `AGENTS.md` | 팀 전체의 금지 경계, 작업 절차, 완료 조건 | 팀 규칙이나 public 경계가 바뀔 때만 |
| `CLAUDE.md` | 실제 프로젝트 구조, 최초 세팅, 빌드·런타임 사용법 | 경로, 명령, 실행 구조가 바뀔 때 |
| `.md/TEAM/TEAM_GAMEPLAY_INTERFACE_HANDBOOK.md` | 담당별 입력·출력 인터페이스와 데이터 정본 | 팀원이 소비하는 public 계약이 바뀔 때 |
| `.md/TEAM/AREA_DATA_LAYER_GUIDE.md` | Area별 optional layer, MapTool과 publisher 지원 범위 | Area 데이터 계약이 바뀔 때 |
| 대응 `*_PLAN.md` | 아직 구현하지 않은 목표와 전체 코드 | 구현 전에 |
| 대응 `*_RESULT.md` | 실제 완료 상태, 검증 증거, 남은 경계 | 검증 후 |

매 작업일 시작에는 `git status --short`, `git fetch`, 현재 브랜치와 대응 PLAN/RESULT를 확인한다. 종료에는 다음 순서를 지킨다.

1. 실제 코드와 데이터의 현재 상태를 다시 확인한다.
2. 바뀐 public 계약만 `AGENTS.md`, `CLAUDE.md`, 팀 사용서에 반영한다.
3. 구현 완료와 미완료를 RESULT에서 분리하고 실행한 검증만 기록한다.
4. 변경 기능에 필요한 최소 컴파일, 변경한 JSON/XML parse와 `git diff --check`를 확인한다. 입력·저장·실행 결과는 해당 기능에서 확인하며 Client와 아레나의 화면 확인은 사용자가 직접 한다.
5. 빌드·중간 산출물을 제외하고 한 기능의 변경을 commit/push 단위로 묶는다. 광역 진단이나 별도 하네스의 실행 여부를 커밋 조건으로 삼지 않는다.

날짜별 진행 로그나 일시적인 오류를 `AGENTS.md`와 `CLAUDE.md`에 누적하지 않는다. 그런 정보는 해당 RESULT에 기록한다. 문서와 코드가 다르면 코드·데이터·실행 결과를 먼저 조사하고 같은 변경에서 문서를 교정한다.

렌더링·이펙트 복원에서 확인된 재사용 원리와 반복 결함, 실제 연결 범위는
`.md/GB/렌더링이펙트복원V2.md`의 해당 항목을 갱신한다. 날짜별 시행착오·빌드 로그는
대응 RESULT에 두고, 조사 후보·소스 반영·빌드·사용자 화면 확인을 서로 구분한다.
기존 차원술사·도화가·창술사·워로드 복구의 shader/carrier/기본값 처리와 같은 증상을 먼저
대조한다. 슬롯은 실제 skillbinding·cue·asset ID까지, 본 부착은 설치된 WModel의 골격 basis와
CModel preScale·socket offset·particle 단위를 함께 실측한다. synthetic anchor의 finite/count
성공을 실제 모델 부착이나 GPU 표시 성공으로 대신 기록하지 않는다. 반복 방지 항목은
`.md/GB/gotchas.md`에도 남기며, 개별 오류 이력은 AGENTS에 누적하지 않는다.

### 이펙트 복원의 방향·크기 점검

- 일부 이펙트만 90도 틀어지거나 크기가 다르면 전체 asset·shader에 같은 회전·배율을
  강제하지 않는다. 실제 occurrence의 원본 TypeData mesh pre-rotation, StartRotation,
  local/world space, notify TRS, socket·부모 basis, 독립 그룹의 전방 변환 순서와 소비자를 확인한다.
- UE FRotator 정수, MeshRotation turn, TypeData degree를 구분하고 좌표계 변환은 기존
  런타임 경로로 한 번만 적용한다. 이미 정상인 sprite·decal·mesh·bone-follow에 보정을 전파하지 않는다.
- 크기는 실제 설치 WModel의 정점·preScale, cm→m, StartSize, notify scale, 골격·owner basis와
  사용자의 occurrence scale을 따로 측정한다. 원본 복원값과 사용자가 요청한 확대값을 구분해 기록한다.
- 수정 후 실제 재생 transform의 중심·전방·메시 법선·축별 크기를 대조하고, 본 부착은 실제
  모델·본을 사용한다. 수치 검증과 사용자의 최종 화면 판정을 구분한다.
- 새로 확인한 원인·적용 범위·재발 방지 절차는 같은 변경에서 `gotchas.md`와
  `렌더링이펙트복원V2.md`에 반영한다. 공통 작업 절차가 바뀌면 이 항목도 갱신하고,
  개별 asset ID·측정값·검증 로그는 대응 RESULT에 남긴다.
- 실행 중 저작 도구의 외부 데이터 반영은 아래 `편집 중 데이터 반영` 절차를 따른다.
  Client 실행 여부만으로 반영을 보류하거나 종료를 요구하지 않는다.

### 편집 중 데이터 반영

- 사용자가 편집하는 동안 코드와 데이터 후보를 준비하고 필요한 컴파일·구조·소비자 검증을
  먼저 끝낸다. 검토 가능한 후보가 완성된 최종 교체 시점에만 저장 여부와 반영 승인을 한 번
  확인한다. 이미 현재 저장본 기준 반영을 명시적으로 승인했다면 다시 묻지 않는다.
- 승인 후 최신 디스크 저장본을 다시 읽어 stable ID와 변경 필드 기준으로 병합한다. 사용자와
  다른 세션의 무관한 변경을 보존하고 오래된 문서 전체를 덮어쓰지 않는다. 같은 필드의 실제
  충돌만 보존한 채 보고하며, 일반적인 실행 중 상태를 충돌로 간주하지 않는다.
- 미저장 메모리 draft는 디스크 병합에 포함되지 않는다. 사용자의 저장 완료 또는 현재 디스크
  저장본 기준 반영 의사를 적용 기준으로 삼는다. 저장 거절을 freshness 검사 제거로 우회하지
  않으며, 교체 직전 hash/revision 재확인·백업·원자적 파일 교체·실패 시 자기 변경 rollback을
  유지한다. 동시 저장으로 변경된 파일은 재확인 없이 덮어쓰지 않는다.
- 데이터 교체와 domain publish에는 Client 종료를 선행 조건으로 두지 않는다. 설치된 파일,
  게시된 런타임 데이터, 실행 중 도구의 Reload와 최종 화면 확인을 구분해 보고한다. 파일 반영을
  메모리 draft나 실행 중 Server까지 자동 갱신된 것으로 설명하지 않는다.
- 사용자 편집을 버리는 Reload·종료를 자동 수행하지 않는다. 실제 점유된 EXE/DLL의 링크나
  확인된 파일 잠금 해제에 필요한 경우에만 해당 프로세스 종료를 별도로 안내한다.

## 계획서 규칙

### 규칙 파일 탐색 순서

계획서, 설계서, 구현 가이드를 작성할 때 다음 순서로 규칙 파일을 찾는다.

1. `.md/GB/계획서하네스규칙.local.md`: 개인 G별 설명·전체 코드·검증 형식. Git에 커밋하지 않는다.
2. `.md/계획서작성규칙.local.md`: 개인 활성화 파일. Git에 커밋하지 않는다.
3. `.md/GB/local.md`: Git으로 공유하는 LostArk 계획서·대화 출력 규칙.
4. `.md/계획서작성규칙.md`: 팀이 합의했을 때만 두는 선택적 root 공유 규칙.
5. `.md/GB/계획서작성규칙.md`: 전체 코드 계획서의 Git 공유 fallback 규칙.

`.md/GB/계획서하네스규칙.local.md`가 있으면 처음부터 끝까지 읽고 계획서와 대화 출력의
형식·문체에 우선 적용한다. 이 파일 또는 개인 활성화 파일이 다른 규칙 파일을 지시하면 그 문서도
처음부터 끝까지 함께 읽는다.
`.md/GB/코드작성규칙.local.md`는 이전 설명 원문 보존본이며 현재 출력 규칙으로 직접 사용하지 않는다.

- 먼저 발견한 파일 하나를 처음부터 끝까지 읽고 그 형식과 문체를 따른다.
- 위 후보 파일이 모두 없으면 누락을 오류로 처리하거나 작업을 멈추지 않는다. 현재 코드와
  요청에 맞는 합리적인 형식으로 계획서를 작성한다.
- 규칙 파일이 없다는 이유만으로 새 규칙 파일을 자동 생성하거나 사용자에게 질문하지 않는다.
- 개인/공유 규칙은 문서의 형식과 문체만 재정의한다. 이 `AGENTS.md`의 팀 작업 경계,
  구현 원칙, 빌드·검증 규칙은 항상 우선한다.

### 공통 최소 계약

- 기본 위치는 `.md/GB/<MM-DD>/YYYY-MM-DD_<TOPIC>_PLAN.md`이다.
- 같은 작업의 계획서가 있으면 새 파일을 만들지 않고 기존 문서를 갱신한다.
- 문서의 섹션 순서, 상세도, 전체 코드 포함 여부는 발견한 규칙 파일을 따른다. 규칙
  파일이 없으면 작업 규모와 독자가 검증하기 쉬운 형태를 작성자가 선택한다.
- 새 C++ 파일을 제안하면 `.vcxproj`와 `.vcxproj.filters` 등록 필요 여부와 검증 방법을
  빠뜨리지 않는다.
- 불확실한 내용은 계획서 안에 표식으로 미루지 않는다. 먼저 실제 코드와 데이터를 조사하고, 그래도 사용자 결정이 필요하면 계획서 작성 전에 질문한다.

## 팀 작업 경계

- `main`은 정본이며 기능 작업은 별도 브랜치와 PR을 사용한다.
- 다른 팀원의 미커밋 변경과 무관한 파일을 되돌리거나 정리하지 않는다.
- 변경한 모든 줄은 현재 요청과 직접 연결되어야 한다.
- `Engine/`, `Client/` 기존 C++ 파일은 파일별 인코딩을 감지해 유지한다. 새 C++ 파일은 UTF-8(BOM 없음), Markdown 문서는 UTF-8로 저장한다.
- 물리 폴더가 소스 구조의 정본이다. `.vcxproj`와 `.filters`는 필요한 항목만 추가하고 기존 필터를 재배치하지 않는다.
- 컴파일·링크 산출물(`exe/dll/lib/pdb/cso`), `EngineSDK`, `.vs`, `imgui.ini`는 소스 커밋에 섞지 않는다. publisher가 생성한 `Client/Bin/DataFiles`, `Server/Bin/DataFiles` 실행 데이터는 아래 Git 전달 계약에 따라 포함한다.

## 렌더링 옵션 정본과 변경 권한

- 모든 rendering option은 팀장이 현재 조율·저장한 값을 정본으로 삼는다. FXAA/anti-aliasing, SSAO, bloom, exposure, gamma, LUT, 조명·환경·scene/region quality 값을 에이전트나 팀원이 임의로 켜거나 이전 값·원본 복원값·다른 PC 값으로 덮어쓰지 않는다.
- 특히 쿠크 Mario1~4는 팀장의 현재 FXAA/anti-aliasing OFF 설정을 유지한다. 패턴·이펙트 복원, merge, publish, 기본값 갱신을 이유로 다시 활성화하지 않는다. 팀장의 명시적인 변경 요청이 있을 때만 해당 옵션을 변경한다.
- 베른 기본 진입 프로필 `scene.bern.neutral-day.v1`의 안개는 OFF가 정본이다. 과거 날짜 설정 복원·merge·publish·원본 복구를 이유로 `fog.enabled`를 다시 켜지 않는다. 팀장이 안개 ON을 별도로 명시 요청할 때만 이 계약을 변경한다.
- 렌더링 관련 파일의 다른 수정이 필요해도 최신 저장본에서 요청한 필드만 병합하고 나머지 팀장 튜닝은 보존한다. 실제 정본·게시 경로와 적용 순서는 `CLAUDE.md`의 렌더링 옵션 정본을 따른다.

- XMX 실시간 표시 배수는 해당 Client 세션의 그래픽 장치가 소유한다. 생성 프레임은 GPU 표시용이며 입력·스킬 판정·Server tick·replication 및 저작 렌더링 프로필을 갱신하지 않는다. 실제 DXGI 제출 수, 생성 프레임의 픽셀 확인, 사용자 화면과 지연 측정은 각각 기록한다.

## 구현 원칙

- 코드 설명 주석은 한국어를 기본으로 한다. 함수·API·타입·변수 이름은 실제 식별자를 유지한다. 새 코드와 사용자가 설명을 요청한 코드에는 무엇을 하는지만 나열하지 말고, 왜 필요한지와 이 계층이 책임지는 구조적 이유를 적는다.
- 함수에는 직접 호출자, 입력과 결과, 변경하는 상태, 실패 시 기존 상태 보존·정리 흐름을 필요한 만큼 설명한다. 포인터·버퍼·큐에는 소유자와 수명, 스레드 접근과 동기화 이유를 적고, 수식에는 변수의 의미·단위·좌표계와 결과를 소비하는 다음 단계를 연결한다. 학습용 복사본에는 함수와 핵심 처리 블록 바로 앞에 충분한 한국어 설명을 둔다.
- 주석에서 확인된 구현·측정과 향후 계획을 구분한다. 식별자를 한국어로 번역해 다시 읽는 주석이나 근거 없는 성능 보장은 쓰지 않는다. 주석 보완을 이유로 무관한 코드의 동작·식별자·인코딩을 바꾸지 않는다.
- 추측보다 현재 코드와 데이터 실측을 우선한다.
- 맵 추출의 가시성은 actor/component·archetype/CDO의 원본 설정에 실제 streaming과
  초기 시퀀스의 Hide/UnHide를 함께 대조해 결정한다. AlwaysLoaded만으로 표시를 확정하지
  않으며, owner·카메라에 부착된 연출 배우를 독립 상시 지형으로 바꾸지 않는다.
  `LV_MODULE`, nav, water, FX 이름이나 navigation 참여만으로 배치를 숨기지 않는다.
  geometry·재질 미지원은 가시성과 별도 실패 근거로 남긴다. 재추출은
  `Tools/LevelPlacementExtractor/README.md`의 schema3·WModel 채널·source 재질 절차를 따른다.
- 기존 Prototype/Clone/Layer/CModel 경로를 확장하고 같은 역할의 두 번째 런타임 경로를 만들지 않는다.
- `CCookedModel`과 `CBinaryAssetObject` 경로는 제거됐다. 신규 기능과 MapTool 에셋은 반드시 `CModel -> CMaterial` 통합 경로를 사용하며 동등한 두 번째 모델 런타임을 만들지 않는다.
- Engine은 범용 기능, Client는 LostArk의 Level, GameObject, 에디터 흐름과 Scene 데이터를 소유한다.
- ImGui는 authoring/debug 선택과 명령을 전달하는 UI다. 제품 UI 이미지를 ImGui 화면에서
  캡처하거나 ImGui widget 자체를 제품 런타임으로 승격하지 않는다. UI 담당자는 ImGui로
  배치한 결과를 `Data/UI` JSON의 stable slot ID, rect, draw order, Resources-relative image
  asset ID로 저장하고 제품 런타임은 그 계약으로 `CUIObject` 계열 image widget을 만든다.
- UI image asset은 `Client/Bin/Resources/UI/<Domain>/...`에 두고 JSON에는 `UI/...` 상대
  asset ID만 저장한다. UI layout 로드도 `parse -> validate -> stage -> commit`을 따르며
  실패하면 기존 화면을 유지한다.
- 제품 UI picking은 world ray `CPicking`을 재사용하지 않는다. viewport 좌표를 layout의
  reference resolution으로 변환한 뒤 visible/enabled widget을 앞쪽 draw order부터 screen-space
  hit test한다. 최상위 widget 하나만 pointer를 소비하고, 소비한 프레임에는 gameplay mouse
  command를 막는다. 결과는 stable widget/command ID를 통해 `CLobbyCommandService`,
  `CLevelTransitionService`, `IPlayerCommandSink` 중 해당 typed 경계로만 제출한다.
- Catalog는 생성 가능한 정의, placement 문서는 배치 인스턴스의 ID와 Transform을 소유한다.
- 안정적인 asset ID와 placement ID를 저장 계약으로 사용한다. Prototype tag, 포인터, vector index는 저장 ID가 아니다.
- 로드는 `parse -> validate -> stage -> commit` 순서로 처리하고 실패하면 생성 중인 객체를 전부 rollback한다.
- Loader 종료는 협력 취소와 bounded join을 사용한다. `TerminateThread`로 worker만 죽여 process를 계속 실행하지 않는다. 취소와 동기 I/O 중단 후에도 제한 시간을 넘기면 전용 timeout exit code로 process fail-fast하며 하네스는 이를 실패로 처리한다.

## 고정 런타임 계약

- Client 시작 Level은 항상 `LOBBY`다. Lobby는 `Test`, `Character Select`, `Valtan`, `KoukuSaydon`, `Bern`, `Maharaka` 여섯 명령만 제공한다. 별도 시나리오 catalog나 Client 실행 인자로 시작 Level을 바꾸지 않는다.
- `CHARACTER_SELECT`는 Lobby가 선택 class로 `WORLD_ID::CHARACTER_SELECT_ARENA` Server 승인을 받은 뒤에만 `LV_LOBBY_CLASSSELECT_SL00` visual map을 연다. offline Preview와 `Preview / Server Play` mode 분기는 없다. 진입한 Level은 승인된 socket을 one-shot handoff로 소비하고 `CClientReplication -> CPlayerController -> IPlayerCommandSink`를 사용해 우클릭 이동과 class quick-slot 스킬을 Server snapshot으로 반영한다. class 썸네일 선택은 별도 Confirm 없이 typed class-change command를 보내며 Server가 같은 `PlayerId/NetEntityId`와 살아 있는 위치를 유지한 채 action/movement/cooldown/combo/HP/resource/stance를 새 profile로 초기화한다. 사망 중 변경은 원래 Server spawn의 navigation-projected 위치에서 부활한다. snapshot의 지속 class state가 Client presentation을 transactionally 교체하고 실패하면 기존 character와 상태 메시지를 유지한다. Character Select가 직접 connect/send/approval을 반복하지 않는다. Server는 필수이며 연결 실패·거부 또는 5초 이내 승인 부재는 Lobby에 남고 자동 local fallback은 없다. 진입 후 disconnect는 replicated state를 정리하고 Lobby로 복귀한다. Server Arena의 Debug ImGui는 일반 몬스터, `MINIBOSS_LUGARU`, Valtan 중 하나의 stable placement/group ID만 typed command sink로 제출한다. 일반 몬스터와 Lugaru는 Area `SpawnGroups.world.json`을, Valtan은 disabled world template을 Server가 navigation/profile 검증 후 활성화하며 Client local spawn은 금지한다. 즉시 SpawnGroup은 실제 entity commit이 성공한 뒤에만 활성화 결과를 회신하고, 마지막 플레이어가 퇴장하면 동적 audition entity와 SpawnGroup 상태를 초기화한다. Client는 broadcast presentation만 생성하고 Valtan prototype은 batch lazy-load한다. Bern/Valtan도 마지막 Server 승인 class를 `C2S_ENTER_WORLD`로 보내고 `S2C_ENTER_ACCEPTED`를 받은 뒤에만 진입한다.
- `CHARACTER_SELECT_ARENA`는 Server 권위 전투를 그대로 사용하되 session마다 별도 `CGameRoom` simulation을 소유한다. 다른 Character Select session의 player, world entity, HP, damage event는 서로 broadcast하지 않는다. 해당 session이 퇴장하면 그 private simulation의 queued `LEAVE`를 처리하고 audition 상태를 초기화한 뒤 폐기한다. `BERN`, `VALTAN_ARENA`, `TRAINING_GROUND`는 계속 world별 shared simulation을 사용한다.
- Character Select의 `Create Character`는 선택 class와 1~32-byte valid UTF-8 nickname을 process-session pending identity로 stage하고, Lobby의 Server-approved Bern entry와 resource/profile activation 및 실제 `Change_Level(BERN)`이 모두 성공한 뒤에만 created identity로 commit한다. 실패는 pending만 취소하고 이전 created identity를 보존한다. created identity가 없는 direct Bern/Valtan/KoukuSaydon/Character Select/Training entry는 process-local `Test-<process-id>` audition nickname을 사용한다. Bern은 pending 생성이 있을 때 그 identity를 우선하며, 직접 audition 입장을 캐릭터 생성으로 commit하지 않는다. nickname은 Server player/session과 world transfer가 보존해 spawn으로 복제하는 display text일 뿐 lookup, Party identity, 고유성 또는 재실행 후 영구 저장 계약이 아니다. Bern/Valtan/KoukuSaydon/Maharaka/Colosseum nameplate는 `CClientReplication`의 Server-replicated nickname read-only view만 그리며 projection/font 실패는 해당 nameplate만 격리한다.
- 2026-10-03 23:59 KST까지 같은 팀 LAN의 공유 Server는 `192.168.200.139:7777`이다. Server listener 기본 bind는 `0.0.0.0`, Client 기본 endpoint는 `192.168.200.139`이며 `Tools/Network/TeamLanEndpoint.json`, `Framework.slnLaunch` profile과 공유 x64 debugger 설정이 같은 계약을 사용한다. `LOSTARK_SERVER_HOST`를 명시하면 그 값을 우선하고 `0.0.0.0`은 Client 접속 주소로 사용하지 않는다. DHCP 주소가 바뀌면 `-AllowExpired`나 개인 `.vcxproj.user`로 우회하지 않고 endpoint 문서, Server/Client 기본값, 팀 사용서와 Network/Server 실행 검증을 같은 변경 단위에서 갱신한다. 격리 harness의 명시적 `127.0.0.1`은 이 공유 endpoint 변경 대상이 아니다.
- 캐릭터 선택 로스터는 EXE마다 빈 6개 슬롯으로 시작하는 process-session 메모리 상태다. 선택한 빈 슬롯에서 생성한 캐릭터는 같은 슬롯을 유지하며 직업순으로 정렬하지 않는다. 캐릭터 선택 복귀는 앞선 명령 처리가 끝난 Server의 typed capture 응답을 받아 인벤토리·장착·강화 단계·내구도·실링·골드·칭호를 해당 local character ID에 보관한 뒤 연결을 닫는다. 저장·복원 대기 중 새 gameplay 명령을 차단하며 응답 identity·sequence·world generation을 확인한다. 재선택 후 Bern의 시작 spawn에서 typed 복원 성공을 확인한 뒤 사용한다. 선택창 모델은 생성 외형 위에 해당 슬롯에 저장된 장착 아바타를 적용한다. 복원 실패·대기 중에는 이전 캐릭터 상태를 덮어쓰지 않는다. 외형·닉네임도 캐릭터별로 유지하고 EXE 종료 후에는 모두 사라진다. 기존 개인 CharacterRoster.json은 읽거나 쓰거나 삭제하지 않는다. Debug/Release 최초 빈 Lobby 진입은 캐릭터 모델을 미리 로드하지 않는다. 월드에서 캐릭터 선택으로 명시 복귀하면 기존 시작되는 운명 Loading에서 실제 채워진 슬롯의 모델·생성 외형·장착 아바타 준비를 끝낸 뒤 Lobby 선택창을 연다. 마지막 active local character ID의 원래 슬롯을 선택하며 준비 실패는 로스터를 보존하고 Loading의 재시도를 제공한다. 생성 화면은 기존 생성용 로더를 사용한다.
- 같은 방 인간 최대 4인 파티는 `IPlayerCommandSink -> Shared -> Server GameRoom -> roster` 계약을 사용한다. nickname은 identity가 아니며 roster 첫 member가 leader다. Bern NPC의 파티 Valtan/KoukuSaydon 입장은 전원의 target admission과 reliable 초기 송신 준비가 끝나기 전에 source player/party/binding을 변경하지 않는다. 준비 실패는 기존 방과 파티를 유지하고 typed party-transfer failure를 표시하며 Lobby admission 거절로 위장하지 않는다. Client local party 생성이나 member별 부분 이동으로 우회하지 않는다. 가이드 차원술사는 서버의 shared Bern에 한 명만 배치하는 안내 NPC다. 시작 때 clone이나 인간 파티를 만들지 않고 최초 owner session에만 안내한다. 시작·종료는 protocol132의 `C2S_GUIDE_CONTROL(122)`을 typed `IPlayerCommandSink`로 제출하며 PartyInvite로 우회하지 않는다. 명시적인 안내 종료와 owner disconnect는 제어·대기·예약 대사를 해제하고 actor를 유지한다. 배 승선·레이드·콜로세움·섬 출발에는 마지막 Bern 위치에 대기하며 성공한 Bern 복귀 신호로만 다시 접근한다. 레이드 동행과 파티 companion 기획은 폐기했다. 가짜 session 없이 기존 이동·용 비행·복제 경로를 사용한다. Guide 저작 정본은 `Data/Guide`, 게시자는 `Tools/GuidePipeline/Publish-Guide.ps1`이며 다른 domain publisher와 독립이다.
- Maharaka 워터팡은 인간 roster와 별도인 Server-owned `WATERPANG_AI` 최대20명을 기존 player 이동·스킬·피격·복제 경로로 처리한다. AI에 가짜 session이나 인간 party slot을 만들지 않는다. NPC 외형은 Server spawn의 stable archetype ID를 기존 `CActorCatalog -> CNpcPresentationAssetService -> CNpc`로 표현한다. AI Tool은 typed command sink의 GET/APPLY/SAVE 및 revision CAS를 사용하며 `Data/AI/MaharakaWaterpangAI.json` 저장은 Server만 수행한다. 실제 경기180초 종료와 같은 섬 외곽 복귀도 Server가 확정한다.
- 최소 수련장은 `dev.training.ground -> LEVEL::DEVELOPMENT -> LV_DEV_TRAINING_GROUND -> WORLD_ID::TRAINING_GROUND` 계약을 사용한다. 새 `LEVEL::TRAINING`을 만들지 않는다.
- 레벨은 `STATIC, LOADING, LOBBY, CHARACTER_SELECT, BERN, VALTAN_ARENA, KOUKUSAYDON_ARENA, DEVELOPMENT, MAHARAKA`만 사용한다. 새 레벨은 enum, registry, loader, 프로젝트 등록과 실제 Server+Client 진입 검증을 한 변경 단위로 추가한다.
- 쿠크세이튼의 자체 코드·파일명·저장 ID는 `KoukuSaydon`, `KOUKUSAYDON`, `koukusaydon` 표기를 사용한다. 월드·보스·패턴·배치·scene ID와 Client/Server 게시 파일은 같은 정본을 소비하며 네트워크 enum의 기존 숫자 값은 유지한다. 원본 에셋의 실제 경로인 `Character/KoukuSaton` 등 출처 별칭과 과거 이름의 제거·금지 검사는 별도 경계다. 새 저장 ID를 코드 한 곳에만 적용하지 않고 저작 정본·publisher·소비자를 함께 변경한다.
- 제품 맵은 `CLevelRegistry` descriptor의 `MAP_LOAD_SCOPE`로 선언한 진입/전투 범위와 배경만 로드한다. Loader와 runtime placement는 반드시 같은 scope를 소비한다.
- 레벨 전환 요청은 `CLevelTransitionService`로 보낸다. `Change_Level`은 현재 Level update가 끝난 뒤 `CMainApp`만 호출한다. `CLevel_Loading`은 로드 성공 시 activation 요청만 제출한다.
- 공식 전역 기능키는 Developer Tools의 F1, follow/free camera 전환의 F6, Profiler 창의 F7이다. Release는 F1 ImGui 허브와 F7 Profiler 창을 명시적으로 열 수 있으며, Capture 수집과 이름 있는 JSON 저장을 지원한다. Release 좌측 상단의 노란 FPS는 표시 모드 설정과 무관하게 항상 표시하며 cinematic HUD 숨김을 따른다. 사용자가 F7에서 시작한 베른 컷신 거리 기록 동안은 FPS·Vtx(VS)·Idx 진단 줄만 예외로 표시한다. 컷신 거리 기록의 간격·범위·자동 저장·비동기 수치 해석은 CLAUDE의 Profiler 계약을 따른다. Debug/Release F1의 `Bern Entrance Camera`는 베른 입장 컷신 FOV를 세션 동안 조절하고 `Start Bern Cutscene`으로 기존 입장 컷신을 명시적으로 재생한다. 저작 JSON이나 일반 이동·선박 카메라는 변경하지 않는다. 기존 Debug 전용 저작 도구는 Release에 추가하지 않는다. Debug Rendering Workbench의 `최적화 A/B`와 Release F1의 `Optimization Benchmark`는 같은 세션 측정기를 사용한다. Release에는 이 비교·결과 저장과 F7 Profiler 캡처를 노출하며 저작 Save/Publish는 열지 않는다. 최적화 스위치는 저작 옵션을 저장하지 않으며 종료·취소·장면 소유권 변경 시 소유한 값만 복원한다. 명시적인 촬영용 숨김 유지만 창 숨김 뒤 preview를 유지할 수 있다. Debug F1 범위는 Lobby·Character Select·Bern·Valtan·KoukuSaydon·Entrance PvP Arena(Colosseum)·Maharaka의 Level Navigation, Camera 자유 이동 속도와 Bern 입장 컷신 재생, Balance Test, Profiler, 광기·무력화·아군/적 체력바 위치 조절과 저장·재로드, Valtan/Kouku의 게시 패턴 재생·중지·관문 보스 처치, Valtan 벽·지형 상태 선택과 Kouku 플레이어·보스 몸체 및 빙고 망치 Collider 표시와 Battle Items의 서버 인벤토리 4종 지급이며 기본은 닫힘이다. F7은 profiler 창만 열고 닫으며 Capture 수집과 이름 있는 JSON 저장은 그 창에서 수행한다. F2~F5, F8~F12로 레벨, 맵, 프로파일러, 도구 상태를 바꾸지 않는다. Debug Bern/Character Select/Valtan/KoukuSaydon의 F1 `World Level Tool` 트리와 `World Scene Tool`은 기존 Level-owned map/Deploy를 차용해 `Pick in world`/`Pick in scene`, 목록 선택과 공용 `Object Details`의 원본 placement/mesh/material 확인, Focus·TRS 편집을 제공한다. 선택 자체는 데이터를 변경하지 않는다. 맵 TRS·표시는 기존 placement edit session의 검증·freshness·Save+Placements publisher를 사용하고 부분 로드에서 미로드 원본 행을 보존한다. Deploy TRS·표시·clip 및 map self-motion은 가역 presentation preview이며 Server 파괴 상태를 변경하지 않는다. 원본 SOURCE_EXACT Deploy 영구 배치와 팀장 렌더링 옵션은 보존한다. free camera에서는 gameplay command 입력을 보내지 않는다. Debug 아레나의 명시적 F1 `Move Player`는 예외적인 저작 명령으로, UI 밖의 한 번 피킹을 `CPlayerController -> IPlayerCommandSink`로 제출한다. Server가 현재 session/world와 navigation·collision을 검증한 뒤 자기 player만 이동하고 snapshot으로 반영하며 Client Transform을 직접 바꾸지 않는다.
- `Client/Bin/Resources`의 최상위 폴더는 `Fonts, Character, Deploy, Effect, Map, Sound, UI` 정확히 일곱 개다. `Resources/LostArk` 래퍼와 `SourceData`를 만들지 않는다.
- 런타임 asset ID는 Resources 상대 경로다. 절대 경로, drive-qualified 경로, `..`로 루트를 벗어나는 경로를 거부한다.
- UI와 gameplay 설정은 JSON만 사용한다. `.cfg` 신규 추가와 runtime cfg reader는 금지한다.
- Git 관리 대상 `Data` 파일은 `Framework.sln` 직속 `Data` SolutionFolder 아래 물리 하위 폴더와 같은 `SolutionItems` 상대 링크로 노출한다. `Tools/Build/data_solution.py`로 목록을 갱신하며 Client 프로젝트의 `None`/`96.DataFiles`에 중복 등록하지 않는다. 원본 파일을 이동·복사하거나 build output `Content`로 만들지 않고, Client/Server `Bin/DataFiles` 게시본과 구분한다.
- MapTool은 `Data/Maps/Authoring`에 저장한다. 검증/publish 도구만 `Client/Bin/DataFiles/Map` 런타임 문서를 교체할 수 있다.

## 팀 인터페이스와 담당 영역

### 기능 단위 작업 모델

<!-- team-contract: vertical-slice-feature-owner; roles-are-not-file-permissions -->

- 아래 담당 표는 파일 수정 권한표가 아니다. 담당 이름은 작업 시작점, 데이터 정본, 런타임
  권위와 우회하면 안 되는 public interface를 설명한다.
- 기능 담당자는 요청받은 기능의 수직 슬라이스를 끝까지 구현한다. 기능에 Server authority가
  필요하면 `Data -> Shared -> Server -> Client presentation/UI`의 필요한 파일을
  같은 변경 단위에서 직접 수정한다. Server 폴더가 다른 담당으로 표시됐다는 이유로 Client
  mock, 로컬 우회, 문서만 남기고 중단하지 않는다.
- 교차 영역 수정은 범위 확장이 아니라 기능 완성에 필요한 계약 연결이다. 다만 UI가 socket을
  직접 호출하거나 Character가 damage를 판정하는 등 아래 금지 경계를 우회해서는 안 된다.
- 같은 파일에 다른 팀원의 미커밋 변경이 있으면 덮어쓰지 않고 먼저 현재 diff를 보존·조정한다.
  역할 분리는 merge 충돌을 줄이는 기준이지, 필요한 서버·클라이언트 구현을 금지하는 장벽이 아니다.
- 완료 기준은 한쪽 구현이 아니라 실제 소비자가 연결된 실행 계약이다. 새 command/state/data를
  추가했다면 실제 소비자까지 연결하고 해당 기능의 입력·저장·실행 및 실패 시 기존 항목 보존을 확인한다.

- UI 담당자는 `CLobbyCommandService`와 `CLevelTransitionService`에 command를 제출하고, 전투 HUD는 `CCombatHUDViewModel`의 읽기 전용 player/boss 상태를 소비한다. UI 코드에서 packet 작성, socket 호출, snapshot 파싱, `Change_Level`을 하지 않는다.
- 입력 담당자는 `CPlayerController -> IPlayerCommandSink` 계약을 사용한다. Controller에서 `CNetworkManager`를 직접 include하지 않는다. Controller는 quick slot 이름과 물리 키만 알고, (class, slot) → skill ID는 `Data/Balance/PlayerSkills.json`의 `inputSlot`을 `CPlayerSkillCatalog`로 조회한다. Controller에 skill ID를 하드코딩하지 않는다.
- Character/Animation 담당자는 `CHARACTER_SPEC`, presentation callback, `CAnimationTargetService`를 사용한다. `Logic_*`에서 DirectInput, socket, packet을 읽거나 `Play_Skill`을 직접 호출하지 않는다. 툴에서 level/layer/part tag/vector index를 추측하지 않는다.
- Character Select와 입장 roster는 `LANCE_MASTER, GUNSLINGER, SLAYER, ARTIST, DIMENSIONMASTER, WARLORD` 여섯 class다. 여섯 class의 quick slot ACTIVE 스킬과 LMB COMBO 평타는 `Data/Balance/PlayerSkills.json`에서 `(characterClass, inputSlot) -> skillId`를 resolve하고 command → Server approval → snapshot → Character presentation 계약을 사용한다. 현재 ACTIVE 슬롯은 Lance Master `Q W E R A S T V ALT_V`, Gunslinger `Q W E R A S D F T V ALT_V`, Slayer `Q W E R A S D F V ALT_V`, Artist `Q W E R A S T V Z ALT_V`, DimensionMaster `Q W E R A S D F T V ALT_V`, Warlord `Q W E R A S D F T X V ALT_V`다. Artist는 `Z` 저무는 달을 사용하고, Warlord는 `X` 전장의 방패와 `Z` 방어 태세 전환을 사용한다. LMB 평타는 각각 `34010/38000/45000/31000/2050010/17000`이고 Server가 `SNAPSHOT_PLAYER::iComboStage`를 확정한다. Client와 Animation Tool은 콤보 단계를 스스로 만들지 않는다.
- playable skill의 Server 수치 정본은 `Data/Balance/PlayerSkills.json`과 `DamageProfiles.json`, presentation 정본은 `Data/Animation/Authored/<Asset>/<Asset>.skillbindings.json`이다. Animation Tool은 Scene Character의 실제 model clip만 현재 class의 skillId에 순서대로 연결해 저장한다. ACTIVE는 하나 이상의 순차 clip, COMBO는 `comboStages`와 정확히 같은 BA 단계 수를 요구한다. `inputSlot`, `skillId`, `skillKind`, timing, damage는 Animation Tool에서 편집하지 않는다. missing/corrupt presentation 문서는 spawn과 Server gameplay를 막지 않고 해당 action 표현만 격리한다. `.skilltiming/.clipmap/.animnotify/.clipseq`와 `Data/Animation/Reference`는 read-only 저작 참고 자료이며 제품 runtime 정본이 아니다. 이동기·스탠스 전환은 아직 별도 수직 슬라이스 범위다.
- Server 담당자는 `Shared` message와 stable world/entity/archetype ID를 경계로 사용한다. Client GameObject, Prototype tag, asset path를 Server에 전달하지 않는다.
- 플레이어·스킬·damage·boss 수치 정본은 각각 `Data/Balance/PlayerProfiles.json`, `PlayerSkills.json`, `DamageProfiles.json`, `BossProfiles.json`이다. 명시적인 `Publish-GameplayBalance.ps1` 실행 또는 Debug F1 Balance Test의 Server-owned `Save + Apply`로 검증·publish하며 생성된 bootstrap을 직접 편집하지 않는다. 후자는 typed numeric revision/field CAS, canonical source 저장과 전 room tick-boundary 활성화를 사용하고 Client 로컬 저장이나 프로세스 재시작을 요구하지 않는다.
- 아이템 정의 정본은 `Data/Items/ItemCatalog.json`이다. 명시적인 `Publish-ItemCatalog.ps1` 실행으로 `Server/Bin/DataFiles/Items/Items.bootstrap`을 생성하며, `CItemCatalog`은 이 생성물만 읽는다. 누락을 JSON 직접 읽기나 hardcoded fallback으로 숨기지 않는다.
- field-level 공식 근거 정본은 `Data/Balance/Reference/Official/2026-08-05.balance-provenance.receipt.json`이다. publisher는 5 profile, 88 skill definition, 63 damage profile과 Valtan encounter의 모든 저작 field coverage/result 일치를 검사한다. F1 Balance Test에서 바뀐 field는 receipt 동기화 단계에서 `PROJECT_TUNED`로 분류하며 공식 basis를 수동 유지하지 않는다. 외부 publisher의 파일 게시만으로 실행 중 Server 적용을 주장하지 않는다. F1 numeric `Save + Apply`는 Server의 저장·게시·전 room 활성화 응답과 numeric snapshot을 받은 뒤 적용 완료로 표시한다.
- 제품 이동과 스킬 이동 보정, Valtan 추적은 `Data/Navigation` authoring에서 publisher가 생성한 Server runtime `.navgrid`를 소비한다. MapTool bake Area는 `<AreaId>.navsource/.navpaint/.navblockers`, 단순 uniform Area는 `<AreaId>.navgrid.json`을 정본으로 사용한다. Client Navigation 결과나 transform을 서버 정답으로 보내지 않는다. 일반 클릭 이동의 로컬 표시는 typed 이동 명령 송신 후 기존 Character navigation 경로로 예측할 수 있다. Server snapshot의 처리 sequence·이동 가능 상태·실효 속도·경유점으로 보정하며 gameplay·충돌·스킬 판정 권위는 Server가 유지한다.
- Map/Encounter 담당자는 catalog 정의와 placement instance를 분리한다. `Gameplay.world.json` authoring은 formatVersion 6이며 actor placement, NPC의 optional `behavior`, `triggerBox`, `collisionBox`, gated `destroyable` 구조를 구분한다. 제품 publisher/runtime는 player spawn/NPC/boss, 정확히 하나의 `movePlayer`, `changeLevel`, `activateSpawnGroup`, `activateEncounter` action을 가진 triggerBox, Server 권위 정적 collisionBox를 지원한다. NPC 제품 presentation은 `Data/Actors/NpcCatalog.json`의 `runtimeStatus=supported` archetype을 모두 지원하며 현재 75종이다. 세부 작업 절차는 `.md/TEAM/NPC_OWNER_HANDOFF.md`를 따른다. `activateSpawnGroup`은 같은 Area의 `SpawnGroups.world.json` stable group ID만 참조하고, `activateEncounter`는 같은 문서의 disabled boss placement ID만 참조한다. movePlayer/changeLevel/activation의 OBB 진입, player collider와 collisionBox의 swept 이동 차단은 Server authority이고 Shared snapshot/spawn/despawn으로 표현한다. changeLevel은 Bern과 Valtan Arena 사이에서만 Server가 source room leave와 target room enter를 확정하고 Client는 `S2C_ENTER_ACCEPTED` 뒤 typed level transition을 제출한다. destroyable과 다른 trigger action은 dynamic navigation·replication·Client presentation이 닫히기 전까지 publisher가 거부하며 authoring parser 존재만으로 제품 지원 완료 처리하지 않는다.
- 수업용 `CMonster`와 `astar/Monster`는 계속 금지한다. 제품 일반 몬스터는 `MonsterCatalog.json` + `MonsterProfiles.json` + Area `SpawnGroups.world.json`을 `Publish-WorldGameplay.ps1`로 publish하고, Server `CSpawnGroupRuntime/CMonsterBrain`과 Shared world entity spawn/snapshot/despawn, Client catalog presentation 경로만 사용한다.
- Valtan 제품 경로의 transform, action, phase, damage 판정은 Server authority다. Client `CValtan`의 로컬 AI는 Development preview 외에 사용하지 않는다. Valtan 최초 레이드 입장은 `Stage_Boss_Assembly`에서 인간 참가자 전원이 Server 기준 10초 집결하면 추가 확인·투표 없이 기존 입장 transaction으로 확정하며, Client local trigger로 encounter를 시작하지 않는다. 파괴 창 안에서 Server provenance가 검증된 첫 파괴 폭탄은 primary 발탄의 남은 갑옷을 같은 명중에서 제거하고 combined part mask로 복제한다.
- 플레이어 스킬, 일반 몬스터, Lugaru, Valtan의 combat overlap은 Engine/PhysX 비의존 Shared XZ primitive 계약을 Server fixed tick에서 평가한다. Client의 character/NPC/Valtan collider는 같은 body radius를 표시하는 Debug mirror이며 hit·damage 권위를 갖지 않는다.
- MapTool gameplay 저장은 `Data/Worlds/<AreaId>/Gameplay.world.json`이 정본이다. `Publish-WorldGameplay.ps1`이 Server bootstrap을 생성하며 생성물을 직접 편집하지 않는다.
- `playerSpawn`은 spawn slot과 transform만 소유하고 `archetypeId`는 `null`이다. 실제 character class는 인증된 session/player selection이 소유한다.

## 사용자 전용 화면 검증 경계

- Artist F, Character Select와 모든 Client Effect 시각 결과는 사용자가 직접 조작하고 최종 visual fidelity를 판정한다.
- 에이전트는 Client나 UI를 자율적으로 실행·조작하지 않고, 화면을 직접 캡처하거나 스크린샷을 만들지 않으며, visual fidelity를 대신 판정하지 않는다.
- 사용자가 대화에 첨부한 스크린샷이나 이미지를 분석해 달라고 요청하면 에이전트는 반드시 열람·분석하고, 관찰된 결함과 가능한 occurrence 진단을 보고한다. 이 분석은 사용자의 최종 육안 판정을 대체하지 않는다.
- `완성`, `복원`, `보이게 해줘`, `눈으로 검증 가능하게 해줘` 같은 일반 구현 요청은 Client/UI 자율 실행·조작이나 화면 캡처 권한이 아니다.
- 에이전트는 빌드, 구조화된 로그와 수치 진단, 실행 준비까지만 수행한다. 그 뒤 Server CMD와 Client 실행 상태, 사용자가 직접 누를 정확한 경로를 보고하고 멈춘다.
- `manual first pixel`, `eye smoke`, `visual PASS`, occurrence 승인은 사용자의 서면 관찰과 결정이 있어야 한다. 에이전트가 대신 PASS로 기록하지 않는다.
- 사용자가 첨부한 이미지는 요청 시 진단·리뷰 입력으로 사용하되 단독 자동 admission이나 완료 증거로 승격하지 않는다. 에이전트가 직접 만든 캡처나 자동 UI 조작 결과는 증거로 사용하지 않는다.

## 코드 작성과 기능 확인

- 코드 작성 전에 실제 호출자, 소유자, 데이터 정본, 실패 소비자를 확인한다. 소비자가 없는 인터페이스와 미래용 placeholder 파일을 추가하지 않는다.
- 함수는 하나의 의미 단위를 소유하고 이름이 그 단위를 설명해야 한다. `Manager`, `Data`, `Handle`, `Temp` 같은 포괄 이름만으로 새 상태를 숨기지 않는다.
- 저장 ID에 pointer, Prototype tag, vector index를 쓰지 않는다. switch fallback으로 모르는 enum/ID를 정상값처럼 처리하지 않는다.
- 파일/네트워크/레벨 로드는 실패 이유를 보존한다. 무한 대기, 부분 commit, silent identity fallback을 금지한다.
- 새 public 계약은 실제 호출자와 소비자가 사용하는 경로에 연결한다. JSON parse와 필요한 version/ID/path 검사를 유지하고, 실패한 항목 때문에 정상 항목이나 기존 저장 상태를 지우지 않는다. 별도 validator나 하네스를 자동으로 추가하지 않는다.
- 밸런스 파일을 매 프레임 읽거나 Client만 reload하지 않는다. runtime Hot Reload는 revision, Server stage, room tick commit, 진행 중 action 정책, snapshot revision, Client 동기화와 실패 시 기존 상태 보존을 함께 구현할 때 활성화한다.
- 데이터 배포 시 해당 domain publisher의 구조 검사를 사용한다. 저작 목록 표시·편집·Save와 일반 컴파일에는 전체 oracle, reference join, publisher를 선행조건으로 붙이지 않는다. 필요한 오류는 해당 항목에 표시하고 정상 항목은 유지한다.

## Git·문서·완료 보고 계약

- `main`에 직접 작업하지 않는다. 사람 작업 브랜치는 팀 명명 규칙을 따르고 Codex 작업 브랜치는 `codex/<topic>`을 사용한다.
- 작업을 시작할 때 `git status --short`로 다른 담당자의 변경과 생성물을 구분한다. 소유권이 불명확한 대규모 dirty worktree에서는 자동 stage/commit하지 않는다.
- 하나의 커밋은 한 기능의 변경만 담는다. 코드, 그 코드가 소비하는 JSON/schema, 필요한 project/filter 등록, PLAN/RESULT 갱신을 같은 변경 단위로 묶는다.
- `Client/Bin/Resources`는 팀장이 Drive로 직접 관리하는 runtime 입력이며 Git index에 추적하지 않는다. 기능 PR은 Resources-relative asset ID와 필요한 물리 위치만 기록하고 binary payload를 force-add하지 않는다. 전체 물리 팩, 추출 원본, 미참조 자산과 build/intermediate 산출물은 커밋하지 않으며 immutable Resource pack, lock, 별도 Resource manifest, hash publish를 완료 조건으로 만들지 않는다.
- `Client/Bin/DataFiles`, `Server/Bin/DataFiles`의 게시된 실행 데이터는 Git으로 전달한다. 변경한 domain의 Data 정본·publisher·소비 schema와 대응 출력을 같은 PR에 포함한다. bootstrap, navigation, world, map, presentation의 필요한 참조 파일도 포함하며, 신규 출력은 일반 `git add`로 추적한다. `.mapassets`와 `.mapplacements`는 기존 Git LFS 규칙을 사용한다. 생성물 수동 편집은 계속 금지하며 해당 publisher로 생성·검증한다. retired Effect 사본, staging/rollback, 로컬 receipt/cache, Resources와 컴파일·링크 산출물은 실행 데이터 전달 대상이 아니다.
- 받는 PC는 같은 commit의 소스와 게시 snapshot을 pull하고 필요한 LFS 실물을 받은 뒤 정상 증분 Product Build를 사용한다. 로컬 저작 변경이 없는데 전체 publish나 navigation bake를 매번 반복하지 않는다. schema/reader를 바꾸는 PR은 대응 데이터를 재게시하고 실제 소비까지 확인한다. bootstrap header/version 불일치는 Git 수신 성공과 별개인 코드·데이터 세대 불일치이며 검사를 완화하거나 authoring 직접 읽기로 우회하지 않는다.
- 계획/결과 문서는 `.md/GB/<MM-DD>/`에 보관한다. `.md/계획서작성규칙.local.md`와 local gotcha는 개인 파일이므로 커밋하지 않는다.
- 완료 보고에는 변경 기능에 필요한 최소 컴파일, 변경한 JSON/XML parse, `git diff --check`와 실제 입력·저장·실행 확인 결과를 기록한다. 사용자가 아직 하지 않은 화면 확인이나 실행하지 않은 검사를 PASS로 기록하지 않는다.
- 문서에 적었다는 이유로 구현을 완료 처리하지 않는다. 구현 상태, 자동 검증 상태, 수동 검증 상태, 다음 단계 항목을 분리해 기록한다.
- 비평 에이전트의 지적은 그대로 결론으로 복사하지 않는다. 실제 코드와 데이터로 재현한 뒤 해당 기능에서 필요한 수정과 확인을 수행한다.
- 팀원 인계에는 필요한 `Client/Bin/Resources` 상대 asset ID와 물리 폴더 위치, Drive 전달 준비 여부를 함께 적는다. Runtime EXE/Data ZIP은 `.md/TEAM/RUNTIME_BUILD_DELIVERY_GUIDE.md`를 따르며 Resource ZIP hash나 Hydrate/Verify 결과를 요구하지 않는다.

## 빌드·검증

```text
기본 반복: 변경 기능 최소 컴파일 → 해당 기능 입력·저장 확인 → 사용자 실제 아레나 재생 확인
Product 빌드: Engine → Shared → Server → Client (SDK·shader·runtime DLL 배포 포함)
```

- 기본 빌드 명령은 `Tools/Build/Invoke-BuildAndRegression.ps1 -Configuration <Debug|Release>`이며 기본 profile은 `Product`다. Product는 컴파일·링크와 정상 MSBuild 배포를 수행한다. `Framework.sln` 기본 Build도 제품 네 프로젝트만 빌드한다. 광역 진단은 사용자가 요청할 때만 실행한다.
- 작업 전에 변경을 데이터/publisher, C++/헤더, HLSL/include/옵션으로 구분한다. 데이터만 바뀌었으면 해당 저장·게시·reload 계약을 확인하며 EXE나 셰이더 빌드를 요구하지 않는다. C++ 또는 HLSL 변경은 정상 증분 Product Build를 사용한다. C++만 수정했다는 이유로 변경됐거나 누락된 CSO까지 강제로 건너뛰지 않는다.
- 통합·stash·checkout 전에 다른 작업을 보존하고, 실제 바뀔 C++/shader 입력과 기존 제품 출력·tracking 경로를 확인한다. shader 재사용이 필요한 통합은 관련 source/include의 디스크 byte hash와 mtime를 전후 비교한다. 동일 tree의 branch 전환 자체를 재빌드 원인이나 데이터 유실로 설명하지 않는다. Git blob이 같아도 checkout의 CRLF 변환·파일 재작성은 디스크 입력을 바꿀 수 있다. 내용이 같은 파일은 복사·생성·재저장하지 않으며 새 worktree에 기존 빌드 캐시가 자동 공유된다고 가정하지 않는다.
- 기존 CSO는 실제 source/include·macro·compiler 옵션·도구체인과 구성·출력/추적 경로가 같은 유효한 증분 출력일 때 정상 Build가 재사용하게 한다. CSO 존재·크기·시각만으로 내용의 최신성을 승인하지 않으며 producer와 배포 복사본의 대응도 확인한다. 통합 후 뒤늦게 mtime를 되돌리거나 tlog를 조작해 재사용을 강제하지 않는다.
- 같은 작업 폴더의 VS와 에이전트는 같은 Visual Studio 설치·toolset·SDK·구성·출력 경로를 사용한다. x64 제품은 C++ host `x64`, SDK tool host `Native64Bit`를 사용한다. 정본 runner 밖의 임시 명령으로 기본 IntDir/OutDir와 도구 설정을 바꾸지 않는다. 별도 컴파일 실험은 중간·최종 산출물을 모두 out 아래에 격리한다.
- 일반 수정·pull·merge 후에는 `Build`를 사용한다. 원인 확인 없이 `Rebuild`, CleanBuild, `.tlog`/`.lastbuildstate`/OBJ/PCH 삭제를 반복하지 않는다. 배포 CSO 존재만으로 현재 소스가 빌드됐다고 간주하거나, timestamp/추적 기록 조작 및 전체 FxCompile 비활성화로 최신 여부를 위장하지 않는다.
- 변경하지 않은 셰이더가 반복 컴파일되면 다음 전체 빌드를 추가하기 전에 기존 Product 결과와 tracking/command/include 기록을 확인한다. 필요한 한 번의 빌드에만 `-BuildLogDirectory`를 사용한다. 과거 명령·전후 로그가 없는 다른 PC의 원인을 현재 설정 하나로 확정하지 않는다.
- 완료 보고는 변경 입력, 실제 컴파일·링크/CSO 변경 범위, 성공·실패, 현재 실행 파일 경로를 구분한다. 병목은 기존 report/binlog의 FXC·CL·Link·publisher별 실측으로 설명하며, 병렬 구간을 합산하거나 shader command→save 경과를 순수 CPU 시간으로 부르지 않는다. 예상 시간은 cache·FXC·게시 범위의 가정을 밝히고 실제 진행이 달라지면 수정한다. 무변경 재실행은 빌드 설정을 바꾼 경우에만 증분 상태 확인에 사용하고 일반 수정마다 전체 진단을 반복하지 않는다. 무빌드 바로가기 실행과 설치기 재실행은 다르며, 설치기는 로컬 수정 빌드와 runtime DataFiles를 배포본으로 교체할 수 있다.
- 정본 Product runner의 컴파일 PASS와 runtime 준비 상태를 구분한다. 기본 경로는 파일 존재, Items·Valtan ClearRewards의 `CheckPublished`, Navigation 영역 목록의 참조 격자 길이와 필수 policy/blocker 헤더를 읽기 전용으로 검사하고 `missingRuntimeInputs`, `invalidRuntimeInputs`, `runtimeDataChecks`로 기록한다. 변경한 domain의 generation/manifest·schema·stable ID·실제 소비 경로와 배포 목록은 별도 내용 검증으로 확인한다. JSON parse·파일 존재·Product PASS를 전체 runtime 내용이나 Core/FullDiagnostic·실제 플레이 PASS로 확대하지 않는다. 실제 Server 시작은 별도로 확인하며, 경고를 없애려고 매 빌드 전체 게시를 켜지 않는다.
- runtime 데이터는 저작 정본·publisher·schema를 변경한 작성자가 해당 domain의 publisher 또는 `Tools/Build/Invoke-BuildDomainOwner.ps1 -Owner <Client|Server|KoukuSaydon>`으로 명시 생성해 함께 전달한다. 받는 PC에서 누락·이전 schema가 확인되면 원인을 먼저 확인하고 해당 domain만 복구한다. VS pre-build publish가 필요한 경우에만 `LostArkPublishRuntimeData=true`를 설정하며 매 pull/build의 필수 단계로 켜지 않는다. 생성물 누락은 목록 편집을 막지 않으며 실제 Server 실행 전 준비한다. 수동 smoke의 Client 작업 디렉터리는 `Client/Default`다.

- 게시 범위는 바뀐 저작 정본·publisher·소비 schema의 domain으로 정한다. owner 전체 게시가 실제로 필요한지 먼저 확인하고 C++/UI 수정만으로 대형 map/projector/navigation을 반복 생성하지 않는다. 반대로 바뀐 runtime generation은 EXE와 별도로 검증·전달하며 compile, publish, 패키지 구성, 사용자 화면·다인 플레이 확인을 각각 기록한다.
- shader 최적화는 실제 전처리 조건·include 영향 범위·기존 entry 공유와 실측 병목을 먼저 확인한다. `/Od`·최적화 비활성화·FXC skip으로 Release 시간을 줄여 완료하지 않는다. 변경한 shader의 public pass·base/group admission·reflection/input signature·material ABI를 유지하고, 같은 toolchain의 컴파일 및 실제 consumer 준비 검증과 사용자 화면 판정을 구분한다. compiler 시간과 GPU 실행 성능은 별도로 측정한다.
- Engine public header를 바꿨다면 Product 빌드로 Engine SDK 반영과 Client 컴파일까지 확인한다.
- 실행 중인 `Client.exe`가 EXE/DLL 출력물을 점유해 링크를 막으면 사용자가 종료한 뒤 다시
  링크한다. 이 조건을 JSON 등 데이터 교체·publish에 일괄 적용하지 않는다.
- 에디터 기능은 변경한 입력·저장·재로드와 실패 시 기존 항목 보존을 확인한다. 아레나의 재생 결과가 예상과 다르면 사용자의 실제 관찰을 기준으로 animation benchmark와 해당 family를 조정한다. Client 실행과 육안 확인은 사용자가 직접 한다.


## 콜로세움 경기와 섬 동행 경계

- 콜로세움 PvP는 WORLD_ID::COLOSSEUM의 실제 match ID와 ACTIVE phase, 양쪽 participant 및
  서로 다른 team을 모두 만족해야 한다. private CGameRoom은 경기별로 소유하며, 직접 미리보기
  입장은 PvP 경기가 아니다. 발탄·쿠크 등 다른 world에는 PvP HP·피해·넉백·도화가 T 배율을 적용하지 않는다.
- 콜로세움 대기열은 첫 대기자의 Server10초 기한에 남은 인간1~4명을 입장 순서대로 양 팀과 자동 파티에 배정한다.
  4명이 모여도 기한은 유지한다. 팀별 다섯 직업 후보 중 부족한 인원을 모집해 인간+용병4명씩 구성하고,
  인간1명 입장일 때만 인간이 없는 상대 팀은 Server가 용병4명을 자동 선택한다. LOADING 준비 후 RECRUITING에서 이동·초대를 허용하며,
  양 팀 모집 완료 후 ENTRY_COUNTDOWN10초 → INTRO8.6초 → COUNTDOWN10초 → ACTIVE120초 → FINISHED를 진행한다.
  선택된 Participants는 최대8명, 후보 포함 Players는 최대14명이며 arrival index는 team+slot*2다.
  COLOSSEUM_MERCENARY_AI는 fake session 없이 기존 player 이동·스킬·피격·snapshot을 사용한다.
  후보와 참가자를 구분하고, 단일 안내 Guide를 party slot에 넣지 않으며 Waterpang AI의 인간 roster 제외 규칙을 유지한다.
- 다섯 직업 용병은 같은 Server 전술 판단을 사용한다. 현재 stance·자원·쿨다운·사거리를 만족하는
  일반 스킬을 최근 반복 감점과 상황 점수로 가중 무작위 선택하며 ALT_V는 별도 기회 판단으로 분리한다.
  실제 공격·남은 투사체·combat object의 시간/범위를 관측해 이동 경로의 위험과 아군/적군 위치를 평가하고,
  표적 유지·위험 회피·제한된 후퇴·재교전을 결정한다. 관측은 피해를 확정하지 않으며 기존 player executor가
  이동·스킬·CC를 최종 승인한다. native COMBO 입력창은 전술 판단 주기와 독립적으로 fixed tick에서 처리한다.
- 참가자의 실제 최대HP는 입장 시 발탄160줄 profile의 피해 기준HP(`damageReferenceHp`, 미지정은 `maximumHp`)에서20줄 분량으로 정하고, 스킬 피해도 같은 기준HP를 고정한다. 발탄 실제 최대HP를 따로 늘려도 명시된 피해 기준HP와 기존 PvP 수치는 유지한다.
  기존 스킬 피해 산식을 재사용하며 Artist T의1/5 및 넉백 거리·이동 시간10%(V0.51m/217ms, ALT_V1.6m/150ms)는 위 PvP guard 아래에서만 적용한다.
  용병 ALT_V는 개별 마지막 승인부터 최소30초 간격이며 기존 더 긴 cooldown도 유지한다. 사망·부활로 이 간격을 초기화하지 않는다.
- Bern↔Maharaka G dock은 기존 typed RAID_ENTRY 전원 동의 UI를 사용한다. solo 포함 admission·초기 송신
  준비가 모두 성공한 뒤 이동하며 실패 시 기존 방·파티를 보존한다. 닉네임·인벤토리·재화·배 복귀 기록을 유지한다.
- 이 계약은 protocol132의 Client/Server를 함께 빌드·배포한다. 이전 zip과 새 Server의 혼용을 호환으로 설명하지 않는다.
