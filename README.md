# 로스트아크 모작 | 한 시간축에서 보스의 연출과 공격 판정을 편집했습니다

**C++ · DirectX 11**　|　4인 팀 프로젝트 · 2026.07–10　|　**홍건보** · 팀장 2개월

보스의 공격을 만들 때는 동작에 맞춰 이펙트와 효과음을 재생하고, 공격이 닿는 순간에만 피해를 줘야 합니다. 연출과 판정을 여러 도구에서 따로 수정하면 동작을 한 번 늦출 때마다 나머지 시점도 다시 맞춰야 했습니다.

게임 화면에서 패턴을 반복 재생하면서 동작과 연출, 판정 구간을 같은 시간축에 놓고 함께 옮길 수 있는 시퀀서를 구현했습니다. 보스의 행동과 서버의 공격 판정도 담당했습니다.

[프로젝트 영상](https://geonbo-game-client.kind-bead-3249.chatgpt.site/#lostark) · [노션 포트폴리오](https://shy-scorpio-3d0.notion.site/43bb8c3c75e281b8b791cdfcb9bf6da3) · [기술소개서 PDF](https://geonbo-game-client.kind-bead-3249.chatgpt.site/media/presentation.pdf) · [코드리뷰서 PDF](https://geonbo-game-client.kind-bead-3249.chatgpt.site/media/code-review.pdf)

**목차**　[도구와 시간축](#보스-패턴-편집) · [그룹 이동](#여러-요소의-간격을-유지하며-이동했습니다) · [레이드 판정](#레이드-전투-판정) · [가림 검사](#가림-검사에-쓰는-시간을-제한했습니다) · [실행 환경](#프로젝트-구성과-실행-환경)

**노션 코드 리뷰**　[01 제작 도구](https://shy-scorpio-3d0.notion.site/43cb8c3c75e281229c60fc6cb189b82c) · [06 레이드](https://shy-scorpio-3d0.notion.site/43cb8c3c75e2816c940cc2900ec0bcad) · [08 최적화와 프로파일링](https://shy-scorpio-3d0.notion.site/43cb8c3c75e2810fb6d1ff27c6b757e8)

[![로스트아크 모작 자막 영상 재생](https://i.ytimg.com/vi/GkypM5AM4ko/maxresdefault.jpg)](https://www.youtube.com/watch?v=GkypM5AM4ko)

**[▶ 자막 영상 보기](https://www.youtube.com/watch?v=GkypM5AM4ko)**

| 영상 구간 | 주요 장면 |
| :--- | :--- |
| [00:00](https://www.youtube.com/watch?v=GkypM5AM4ko&t=0s) | 레이드 하이라이트 |
| [03:30](https://www.youtube.com/watch?v=GkypM5AM4ko&t=210s) | 쿠크세이튼 3관문 쇼타임 |
| [10:18](https://www.youtube.com/watch?v=GkypM5AM4ko&t=618s) | 통합 리소스 툴 |
| [11:31](https://www.youtube.com/watch?v=GkypM5AM4ko&t=691s) | 보스 패턴 시퀀서 편집 |
| [13:50](https://www.youtube.com/watch?v=GkypM5AM4ko&t=830s) | 여러 박스를 함께 옮기는 그룹 이동 |
| [15:49](https://www.youtube.com/watch?v=GkypM5AM4ko&t=949s) | 이펙트 툴에서 효과 재생 |
| [1:00:54](https://www.youtube.com/watch?v=GkypM5AM4ko&t=3654s) | 게임 플레이 시작 |

## 보스 패턴 편집

공격 연출을 만들 때 [통합 리소스 툴](Client/Private/CompositionResourceTree.cpp#L20-L67)에서 사용할 자료를 고릅니다. 이펙트 툴에서 시각 효과를 미리 보고, 시퀀서에서 동작과 효과음, 충돌 영역을 언제 재생할지 정합니다.

~~~text
리소스 선택 → 시간축에 배치 → 그룹 이동 → 편집 원본 저장 → 실행 데이터 게시
                  ↓
            게임 화면에서 반복 재생
~~~

시퀀서에서는 원본 리소스와 시간축에 놓인 재생 구간을 구분합니다. 구간마다 고유한 배치 ID를 부여하고 재생에 필요한 원본 ID를 함께 저장했습니다.

여러 곳에 배치한 같은 효과음 중 하나만 늦추려면 원본 파일 이름만으로는 편집할 위치를 찾을 수 없습니다. [선택한 배치의 ID로 행을 찾고](Client/Private/KoukuSaydonActionWorkbench_Presentation.cpp#L1173-L1183) 연결된 원본 ID까지 일치할 때만 편집 후보의 행을 교체합니다.

### 여러 요소의 간격을 유지하며 이동했습니다

시간축의 박스 하나는 특정 연출이나 판정의 시작 시각과 길이를 나타냅니다. 이펙트와 효과음을 함께 옮길 때 한쪽만 패턴 끝에 멈추면 소리와 빛이 맞던 장면이 어긋납니다. [이동할 대상과 이동량](Client/Private/KoukuSaydonActionWorkbench_Internal.h#L46-L51)을 한 구조체에 담았습니다. 연출과 연결된 판정은 각각 목록으로 관리하되, 이동량은 하나만 둡니다.

~~~cpp
struct PRESENTATION_TIMELINE_MOVE
{
    // occurrenceIds는 Presentation 배치, logicIds는 함께 움직여야 할 Logic 배치 ID다. 공유 Logic 정의 ID가 아니다.
    std::vector<std::string> occurrenceIds, logicIds;
    std::int64_t deltaMs = 0;
};
~~~

[준비 단계](Client/Private/KoukuSaydonActionWorkbench_Helpers.cpp#L692-L719)에서 선택한 배치 중 가장 이른 시작점과 가장 늦은 끝점을 구합니다. 패턴의 앞뒤 경계를 모두 지킬 수 있도록 요청한 이동량을 한 번만 제한합니다.

~~~cpp
staged.deltaMs = std::clamp(requestedDeltaMs, -earliest, std::int64_t(Pattern_DurationMs(pattern)) - latest);
outMove = std::move(staged);
outStatus.clear();
return true;
~~~

예를 들어 끝까지 각각 420ms와 120ms 남은 두 배치를 300ms 늦추면 둘 다 120ms씩 움직입니다. [현재 편집본을 복사한 뒤](Client/Private/KoukuSaydonActionWorkbench_Presentation.cpp#L537-L573) 연출과 판정 양쪽에 같은 값을 더합니다. 아래는 연결된 판정에 적용하는 부분입니다.

~~~cpp
for (const auto &id : move.logicIds)
{
    auto *box = Find_LogicBox(*pattern, id);
    box->iStartMs = static_cast<std::uint32_t>(std::int64_t(box->iStartMs) + move.deltaMs);
}
~~~

그룹 밖의 충돌 영역도 같은 판정 구간을 쓴다면 선택하지 않은 공격까지 달라질 수 있습니다. [공유 여부를 검사해](Client/Private/KoukuSaydonActionWorkbench_Helpers.cpp#L708-L715) 이동을 취소합니다. 드래그 도중에 편집본이나 선택 대상이 달라지면 변경을 취소합니다. 문서를 복사하는 비용이 들지만, 검사를 마친 사본만 확정하므로 일부 구간만 이동한 상태가 원본에 남지 않습니다.

| 작업 | 구현 | 코드 |
| :--- | :--- | :--- |
| 리소스 배치 | 리소스를 끌기 시작할 때 선택한 내용을 보관하고, 시퀀서에 놓을 때 같은 항목인지 확인합니다. | [드래그와 드롭](Client/Private/CompositionResourceTree.cpp#L20-L67) |
| 시간축 구성 | 앞 단계의 길이를 누적해 애니메이션 시작 시각을 구하고, 판정·소환·연출을 같은 시간축에 표시합니다. | [시작 시각 계산](Client/Private/KoukuSaydonActionWorkbench_Timeline.cpp#L41-L74) · [반복 구간과 원본 연결](Client/Private/KoukuSaydonActionWorkbench_Timeline.cpp#L75-L123) |
| 패턴 게시 | 시퀀서 작업 공간에서는 미리보기와 저장까지 지원합니다. 패턴 편집 화면에서 게시할 때 저장하지 않은 변경이나 디스크의 원본 변경이 있으면 중단합니다. | [게시 전 검사](Client/Private/KoukuSaydonActionWorkbench_Publish.cpp#L41-L59) |

## 레이드 전투 판정

### 빠르게 돌진하는 보스의 이동 경로를 검사했습니다

한 번의 위치 갱신으로 보스가 벽을 지나칠 수 있어 도착점만 검사하면 충돌을 놓칠 수 있습니다.

서버에서 돌진 경로 전체를 검사합니다. 발탄의 충돌 반경을 고려해 첫 번째 벽 바로 앞에서 돌진을 멈추고, 그 벽이 파괴 대상인지 확인합니다.

[돌진 경로 검사](Server/Private/GameRoom_ValtanSimulation.cpp#L591-L627) → [정지 위치 계산과 지형 파괴](Server/Private/GameRoom_ValtanSimulation.cpp#L628-L652)

### 폭발 순간에 각 플레이어의 보호 상태를 확인했습니다

같은 폭발을 맞아도 특정 보호 효과가 남은 플레이어만 살아남는 공격이 있습니다. 일반 무적 여부만 확인하면 이 공격을 막을 수 없는 효과까지 허용하게 됩니다.

쿠크세이튼의 빙고 패턴에서 서버는 생존자 중 한 명에게 폭탄 표식을 부여하고, 표식을 세 번 부여할 때마다 특수 패턴을 예약합니다. 폭발 순간에는 파티원별로 빙고 줄 완성 효과나 이난나의 보호가 남아 있는지 확인합니다. 일반 무적이나 아이템으로 얻은 보호 효과는 이 판정에서 제외합니다.

[폭탄 표식](Server/Private/GameRoom_KoukuPlayerCommands.cpp#L486-L506) → [특수 패턴 전환](Server/Private/GameRoom_KoukuRaidFlow.cpp#L446-L496) → [파티원별 피해 판정](Server/Private/GameRoom_KoukuMechanics.cpp#L456-L497) · [전환 실패 시 상태 보존 테스트](Server/Private/ServerGameplayContractTests_KoukuRaid.cpp#L394-L461)

## 가림 검사에 쓰는 시간을 제한했습니다

지형 뒤에 완전히 가려진 물체까지 그리면 화면에 보이지 않는 부분에도 그리기 명령을 제출하게 됩니다. 반대로 가려진 물체를 모두 찾아내려다 보면 지형을 검사하는 작업 자체가 길어집니다.

[CRenderer::Cull_StaticOcclusion](Engine/Private/Renderer.cpp#L1343-L1384)은 가림 판정에 쓸 지형의 수와 삼각형 수를 제한하고, 깊이 정보를 만드는 도중에도 경과 시간을 확인합니다. [검사를 마친 뒤](Engine/Private/Renderer.cpp#L1399-L1405) 가려졌다고 확정한 항목만 제외합니다.

~~~cpp
m_OcclusionVisibleQueue.reserve(objects.size() - size_t(rejected));
for (size_t i = 0; i < objects.size(); ++i)
    if (m_OcclusionHidden[i] != 1u) m_OcclusionVisibleQueue.push_back(objects[i]);
objects.swap(m_OcclusionVisibleQueue);
m_OcclusionVisibleQueue.clear();
~~~

검사를 일찍 멈추면 일부 물체가 더 그려질 수 있습니다. 가려졌다는 근거가 부족한 경우 그리기 목록에 남겨 화면에서 물체가 사라지는 오류를 피했습니다.

## 프로젝트 구성과 실행 환경

| 경로 | 역할 |
| :--- | :--- |
| [Engine](Engine/) | DirectX 11 렌더링과 게임 오브젝트 관리 |
| [Client](Client/) | 게임 화면, 레이드 연출, 리소스 툴과 보스 패턴 편집기 |
| [Shared](Shared/) | 클라이언트와 서버가 공유하는 패킷과 통신 규약 |
| [Server](Server/) | 전투 방 관리, 보스 행동 결정과 공격 판정 |
| [Data](Data/) | 보스 패턴, 애니메이션, 이펙트 등 편집 원본 |

Visual Studio 2022에서 [Framework.sln](Framework.sln)을 엽니다. 대용량 맵 데이터는 Git LFS로 받습니다. **실행에 필요한 모델·텍스처·사운드는 별도 관리**하므로 저장소만 내려받으면 게임을 실행할 수 없습니다. 리소스 배치 경로는 [실행 환경 안내](.md/TEAM/RUNTIME_BUILD_DELIVERY_GUIDE.md)에서 확인할 수 있습니다.
