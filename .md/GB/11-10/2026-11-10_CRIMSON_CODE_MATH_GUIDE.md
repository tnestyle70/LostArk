# 배치 하나와 프레임 하나를 끝까지 따라 읽기

LostArk 작업 폴더의 `CrimsonDesert`는 이 PC의 D 드라이브 연구 폴더를 가리킨다. 아래 원본 링크는 해당 로컬 연결에서 열린다. Git에는 분석 절차와 LostArk 구현만 들어간다. [로컬 자료 입구](../../../CrimsonDesert/시작하기.md)

## G00 던전에서 보이는 상자는 어느 파일에 있는가

인스턴스의 위치와 메시의 정점은 다른 파일에 있다. 설치본의 한 던전 LEVELINFO에서 16바이트 UUID를 읽고, PALEVEL에서 같은 16바이트를 찾았다. 레코드의 타입 인덱스가 prefab 경로를 고른다. 그 prefab의 MeshComponent가 PAMI를 가리키고 PAMI의 XML 속성에 실제 PAM 경로가 있다. 이 한 건에서는 로컬 translation이 약 `(1.537109, 0.408936, 0.600342)`였다. 부모 변환을 조사해야 전역 위치를 알 수 있다. OBJ를 열면 7개 submesh, 정점 7,956개, 인덱스 13,338개가 들어 있다. 인덱스 3개가 한 삼각형이므로 4,446면이다. [UUID·원본 오프셋·메시 검증](../../../CrimsonDesert/build-26480954/geometry-placement/README.ko.md) · [OBJ](../../../CrimsonDesert/build-26480954/geometry-placement/cd_box_close_04a_broken.obj)

LostArk에서는 `CMapPlacementRuntime`이 배치와 asset ID를 연결하고 `CModel`이 삼각형 데이터를 제공한다. Object Details는 선택한 정적 메시의 pretransform 적용 LOD0 위치와 인덱스를 읽어 DXR 가속 구조를 만든다. 따라서 메시를 선택해 검사하는 기능은 Server의 인스턴스 위치나 충돌 결과를 수정할 필요가 없다. [배치 소비자](../../../Client/Private/MapPlacementRuntime.cpp) · [모델](../../../Engine/Private/Model.cpp) · [GPU 소비자](../../../Client/Private/WorldSceneDxrPreview.cpp)

같은 구조를 다른 장소에서 찾으려면 `world-placement.sqlite`에서 프리팹 경로나 장면 이름으로 시작한다. LEVELINFO 18,492개와 PALEVEL 24,379개에서 검증한 world/tiled 변환은 2,645,280건이다. 이 중 타입과 원본 프리팹 경로까지 확인한 702,242건이 7,144종을 참조한다. 던전 상자는 LostArk의 기존 변환기로 구운 WModel과 DDS도 있다. `CModel`로 다시 읽은 7개 메시의 삼각형 4,446개를 원본과 대조했다. [배치 조회 SQL](../../../CrimsonDesert/build-26480954/geometry-placement/corpus/배치_전수_읽기.md) · [메시 전수 색인](../../../CrimsonDesert/build-26480954/mesh-inventory/README.ko.md) · [상자 WModel 검증](../../../CrimsonDesert/build-26480954/geometry-placement/lostark-wmodel/README.ko.md)

## G01 미션과 스킬을 같은 이름으로 추측하지 않기

마르니 저택 퀘스트 키 1000055의 다섯 번째 미션은 1000772다. 이 미션의 실행 스테이지는 1013082이고 보상 집합은 1013668이다. 집합이 아이템 1000547을 최소 100개, 최대 100개 지급하도록 참조한다. 한국어 문자열에서 확인한 이름은 **톱니**다. 이 스테이지의 저장 좌표는 0이다. 다른 스테이지의 유효한 좌표까지 같은 미션의 세계 위치로 붙이면 잘못된 설명이 된다. [키와 원본 필드](../../../CrimsonDesert/build-26480954/gameplay/quest-mission-item-example.json) · [좌표 목록](../../../CrimsonDesert/build-26480954/gameplay/stageinfo-coordinates.tsv)

찌르기는 스킬 10156과 학습 지식 40013이 서로를 참조한다. 입력 맵에서 같은 지식을 통해 기본 왼쪽 Shift + 우클릭과 패드 RB + Y가 연결된다. 스킬의 영상 참조는 5.208초짜리 설명 영상으로 해소된다. 이것으로 스킬 선택과 설명창 재생을 설명할 수 있다. 피해량과 실제 공격 판정 시점은 이 링크만으로 계산할 수 없다. LostArk의 경우 입력 명령을 제출하는 곳과 전투를 실행하는 곳은 Client command sink와 Server GameRoom이다. [입력·영상 근거](../../../CrimsonDesert/build-26480954/gameplay/skill-lunge/skill-input-reference.json) · [명령 인터페이스](../../../Client/Public/PlayerCommandSink.h) · [서버 명령 처리](../../../Server/Private/GameRoom_PlayerCommands.cpp)

미션 스테이지의 명시적 비영점 위치 44,880건은 X/Z 지도로 볼 수 있다. 각 점은 스테이지의 위치 필드 한 건을 뜻한다. 메시 인스턴스를 찾을 때는 앞의 배치 DB를 사용한다. [스테이지 좌표 지도](../../../CrimsonDesert/build-26480954/gameplay/stage-positions.png)

## G02 어떤 수식이 배포 코드에 남는가

DXIL 명령에는 연산 대상과 리소스 슬롯이 남는다. 예를 들어 RR 가이드 준비의 한 분기에서 입력을 `(Nx, Ny, Nz, r)`라고 하면 `d = Nx² + Ny² + Nz²`, `k = 1/√d`를 구하고 `(kNx, kNy, kNz, r)`를 UAV에 쓴다. `(3, 4, 0, 0.25)`를 대입하면 `(0.6, 0.8, 0, 0.25)`다. 복원한 수식은 RR 모델에 넣는 **가이드 버퍼 준비**까지 설명한다. 신경망 내부 연산까지 이 파일에서 읽을 수 있다는 뜻은 아니다. [셰이더 원문·SSA 행·세 수식의 CPU 검산](../../../CrimsonDesert/build-26480954/shaders/arithmetic/formulas/셰이더_수식_3건.md)

같은 방식으로 로컬 톤매핑의 노출 가중치와 광원 휘도를 합산하는 compute shader도 따라갈 수 있다. 원본 84,432개 PADXIL occurrence가 33,799개 고유 DXIL 프로그램에 연결되고, 45종 LLVM opcode 및 타입별 DX 호출의 히스토그램이 있다. 정적 명령 개수와 한 프레임의 GPU 시간은 다른 측정값이다. [연산 색인](../../../CrimsonDesert/build-26480954/shaders/arithmetic/셰이더_명령_색인.md)

LostArk의 XMX 입력에서는 현재 픽셀 중심을 `p=(x+0.5,y+0.5)`, 표시 크기를 `(W,H)`라고 둔다. D3D NDC 깊이 z와 정규 좌표로 `c=(2p.x/W−1, 1−2p.y/H, z, 1)`을 만들고, 행벡터 규약으로 `c_prev = c · inverse(V_now·P_now) · V_prev · P_prev`를 계산한다. w로 나눠 이전 픽셀 중심을 복원하고 현재 중심을 빼면 현재→이전 변위(px)가 된다. 카메라만 움직인 픽셀은 깊이로 검증한다. 움직이는 전경은 UI 이전 두 색 영상에서 패치 비용을 비교하고 가림·깊이·색 일치 조건을 적용해 이동을 추정한다. 이전 프레임의 스킨 정점이 없으므로 투명 효과와 가림 해제에서는 오차가 남을 수 있다. [GPU 수식](../../../Engine/Bin/ShaderFiles/Shader_LiveFrameMotion.hlsl) · [색·깊이와 시간축 이력 소유자](../../../Engine/Private/LiveFrameInputs.cpp)

## G03 EXE에서 확인할 수 있는 것

설치된 51개 PE 모듈 중 이름이 Engine.dll 또는 Shared.dll인 것은 없었다. EXE의 `.shared`에는 x64 예외 디렉터리가 있고, 해당 범위 정보로 디스어셈블리를 인덱싱했다. LostArk에서는 반대로 소스의 Shared 프로젝트와 Engine DLL 경계가 직접 보인다. 같은 영문 이름을 근거로 두 프로젝트의 모듈 구성을 일대일로 옮길 수는 없다. [모듈 표](../../../CrimsonDesert/build-26480954/pe/modules.json) · [RVA와 호출 조회](../../../CrimsonDesert/build-26480954/pe/실행파일_디스어셈블리_읽기.txt)

`PearlAbyssEngine.ShowDebugConsole`과 `HideDebugConsole`의 직접 참조가 같은 x64 범위 안에 있다. 설치본의 paconfig에는 `gEffectDeveloperMode=0`이 있고, 주석은 이펙트 개발자 모드다. 여기까지는 배포 코드와 설정의 정적 관찰이다. 키를 눌러 콘솔을 열거나 특정 명령으로 상태가 변하는 과정은 이 작업에서 실행하지 않았다. [콘솔 참조 의사코드](../../../CrimsonDesert/build-26480954/pe/examples/retail_006d88c0.c) · [프레임 생성 리소스 태깅 의사코드](../../../CrimsonDesert/build-26480954/pe/examples/retail_042441c5.c)

## G04 스크린샷의 조절값은 어떤 코드에 연결되는가

이미지 #1 위쪽은 드라이버 모델 override, #1 아래쪽과 #2는 붉은사막용 RenoDX, #3은 별도 DLSS 도구의 NR 탭이다. 39% Resolution Scale은 이 NR 단계의 입력 크기에 해당한다. MFG의 6배는 실제 두 프레임 사이에 표시할 중간 프레임을 최대 다섯 장 만드는 설정이다. LostArk에서 화면 수를 늘려도 Server의 스킬·피해 판정 tick은 실제 월드 시뮬레이션이 소유한다. [103개 항목의 소유자·실제 대응](../../../CrimsonDesert/build-26480954/render-options/렌더링_옵션_대조.tsv) · [MFG Unlock 1.8.0](https://github.com/mavismmg/MFGAdaUnlock-RenoDx/releases/tag/1.8.0)

제품 UI 복원도 같은 식으로 입력과 소비자를 나눌 수 있다. 붉은사막의 퀘스트 HTML 위젯에서 CSS, texture ID, atlas XML을 거쳐 1024² DDS의 `(909,438,100,79)` 영역을 찾았다. LostArk에서는 layout의 stable slot·rect·draw order·Resources-relative image ID를 저장하고 해당 widget을 런타임에서 만든다. [UI 바인딩과 원본 이미지](../../../CrimsonDesert/build-26480954/gameplay/ui/quest-panel/binding.json) · [LostArk UI 런타임](../../../Client/Public/UILayoutRuntime.h)
