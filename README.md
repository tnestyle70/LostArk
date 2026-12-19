# 로스트아크 모작 | 발탄·쿠크세이튼 레이드

**C++ · DirectX 11**　|　4인 팀 프로젝트 · 2026.07–10　|　**홍건보** · 팀장 2개월

발탄의 돌진부터 쿠크세이튼 3관문 빙고까지, 보스의 행동과 공격 판정을 구현했습니다. 팀원이 보스 동작을 재생하며 이펙트와 타격 판정의 시점을 조정할 수 있도록 **보스 패턴 시퀀서**를 만들었습니다.

[![로스트아크 모작 자막 영상 재생](https://i.ytimg.com/vi/GkypM5AM4ko/maxresdefault.jpg)](https://www.youtube.com/watch?v=GkypM5AM4ko)

**[▶ 자막 영상 보기](https://www.youtube.com/watch?v=GkypM5AM4ko)**　·　[포트폴리오에서 챕터 선택](https://geonbo-game-portfolio.easy-myna-1956.chatgpt.site/#lostark)

| 영상 구간 | 주요 장면 |
| :--- | :--- |
| [00:00](https://www.youtube.com/watch?v=GkypM5AM4ko&t=0s) | 레이드 하이라이트 |
| [03:30](https://www.youtube.com/watch?v=GkypM5AM4ko&t=210s) | 쿠크세이튼 3관문 쇼타임 |
| [10:18](https://www.youtube.com/watch?v=GkypM5AM4ko&t=618s) | 통합 리소스 툴 |
| [11:31](https://www.youtube.com/watch?v=GkypM5AM4ko&t=691s) | 보스 패턴 시퀀서 편집 |
| [1:00:54](https://www.youtube.com/watch?v=GkypM5AM4ko&t=3654s) | 게임 플레이 시작 |

## 보스 패턴 편집

보스가 같은 공격을 세 번 반복하면 시퀀서에는 세 동작이 서로 다른 시각에 표시됩니다. 각 동작에 재생용 ID를 따로 부여하고 원본 ID도 함께 저장해, 어느 구간을 선택해도 편집할 원본을 찾을 수 있게 했습니다.

| 작업 | 구현 | 코드 |
| :--- | :--- | :--- |
| 리소스 배치 | 리소스를 끌기 시작할 때 선택한 내용을 보관하고, 시퀀서에 놓을 때 같은 항목인지 확인합니다. | [드래그와 드롭](Client/Private/CompositionResourceTree.cpp#L20-L67) |
| 시간축 구성 | 앞 단계의 길이를 누적해 애니메이션 시작 시각을 구하고, 판정·소환·연출을 같은 시간축에 표시합니다. | [시작 시각 계산](Client/Private/KoukuSaydonActionWorkbench_Timeline.cpp#L41-L74) · [반복 구간과 원본 연결](Client/Private/KoukuSaydonActionWorkbench_Timeline.cpp#L75-L123) |
| 패턴 게시 | 편집 내용이 저장되지 않았거나 디스크의 원본이 바뀌면 게시를 멈춥니다. | [게시 전 검사](Client/Private/KoukuSaydonActionWorkbench_Publish.cpp#L41-L59) |

## 레이드 전투 판정

### 발탄 돌진과 벽 충돌

발탄이 한 번에 벽 너머까지 이동해도 충돌을 놓치지 않도록 서버에서 이동 경로 전체를 검사합니다. 발탄의 충돌 반경을 고려해 첫 번째 벽 바로 앞에서 돌진을 멈추고, 그 벽이 파괴 대상인지 확인합니다.

[돌진 경로 검사](Server/Private/GameRoom_ValtanSimulation.cpp#L591-L627) → [정지 위치 계산과 지형 파괴](Server/Private/GameRoom_ValtanSimulation.cpp#L628-L652)

### 쿠크세이튼 빙고의 폭발과 생존 판정

서버는 빙고판 위의 생존자 중 한 명에게 폭탄 표식을 부여하고, 표식을 세 번 부여할 때마다 특수 패턴을 예약합니다. 폭발 순간에는 파티원별로 빙고 줄 완성 효과나 이난나의 보호가 남아 있는지 확인합니다. 일반 무적이나 아이템으로 얻은 보호 효과는 이 판정에서 제외합니다.

[폭탄 표식](Server/Private/GameRoom_KoukuPlayerCommands.cpp#L486-L506) → [특수 패턴 전환](Server/Private/GameRoom_KoukuRaidFlow.cpp#L446-L496) → [파티원별 피해 판정](Server/Private/GameRoom_KoukuMechanics.cpp#L456-L497) · [전환 실패 시 상태 보존 테스트](Server/Private/ServerGameplayContractTests_KoukuRaid.cpp#L394-L461)

## 프로젝트 구성과 실행 환경

| 경로 | 역할 |
| :--- | :--- |
| [Engine](Engine/) | DirectX 11 렌더링과 게임 오브젝트 관리 |
| [Client](Client/) | 게임 화면, 레이드 연출, 리소스 툴과 보스 패턴 편집기 |
| [Shared](Shared/) | 클라이언트와 서버가 공유하는 패킷과 통신 규약 |
| [Server](Server/) | 전투 방 관리, 보스 행동 결정과 공격 판정 |
| [Data](Data/) | 보스 패턴, 애니메이션, 이펙트 등 편집 원본 |

Visual Studio 2022에서 [Framework.sln](Framework.sln)을 엽니다. 대용량 맵 데이터는 Git LFS로 받습니다. **실행에 필요한 모델·텍스처·사운드는 별도 관리**하므로 저장소만 내려받으면 게임을 실행할 수 없습니다. 리소스 배치 경로는 [실행 환경 안내](.md/TEAM/RUNTIME_BUILD_DELIVERY_GUIDE.md)에서 확인할 수 있습니다.
