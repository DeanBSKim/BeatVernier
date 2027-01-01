# BeatVernier

**한국어** · [English](README.en.md) · **1.0 RC2** · 출시 후보판

베이스를 치면서 각 음이 박보다 얼마나 빠르거나 늦었는지 바로 확인하세요. **−12 ms**면 기준보다 12밀리초 먼저, **+8 ms**면 8밀리초 늦게 연주했다는 뜻입니다.

클릭을 듣는 박과 연주를 판정하는 간격을 따로 정할 수 있습니다. 2·4박에만 클릭을 틀고, 나머지 박을 스스로 채우며 16분음표까지 확인해 보세요.

![2박과 4박 위에 민트색 선이 켜진 BeatVernier 연습 화면](docs/windows-0.7.png)

*0.7 화면 예시입니다. 상단 숫자 위의 선은 클릭이 울릴 박을, 하단 박자는 판정 간격을 나타냅니다.*

## 처음 연습하기

**Windows 10·11 x64** · DAW를 닫고 `BeatVernier-Setup.exe`를 실행하세요. 독립 앱과 VST3가 기본 선택됩니다. 바탕 화면 바로가기는 선택 사항입니다. **English**를 누르면 선택을 유지한 채 영어로 전환합니다. 설치 후 시작 메뉴에서 BeatVernier를 여세요.

**macOS 12 이상** · Intel과 Apple Silicon 모두 `BeatVernier.dmg`를 엽니다. 앱은 Applications로, 플러그인은 Finder에서 ⇧⌘G로 연 `~/Library/Audio/Plug-Ins/VST3` 폴더로 복사하세요. 폴더가 없으면 직접 만드세요. [한영 설치 안내](macos/Install.txt)

RC2는 Windows 코드 서명과 Apple 공증 전 시험판으로, 운영체제가 실행을 제한할 수 있습니다. GitHub의 **Code → Download ZIP**은 [소스 코드](docs/build.md)입니다.

1. **입력을 고릅니다.** 설정 → 오디오에서 베이스를 오디오 인터페이스에 연결했다면 **DI**와 해당 입력 채널을, 노트북 마이크를 쓴다면 **MIC**를 선택하세요.
2. **소리를 확인합니다.** 유선 헤드폰을 연결하고 볼륨을 낮추세요. 앱에서 베이스를 들으려면 **Monitor**에서 연결한 입력을 고르고 인터페이스의 Direct Monitor를 끄세요.
3. **클릭을 설정합니다.** 80 BPM으로 맞추고 하단 박자에서 **1/16**을 고르세요. 상단 **2**를 Shift와 함께 누른 뒤 **4**를 누릅니다.
4. **시작**을 누르고 네 박을 센 뒤 한 음으로 8분음표를 네 마디 연주해 보세요. 두 번째에는 같은 박자로 평소 즐겨 치는 베이스 라인을 연주하세요.

**결과 읽기** · 점이 왼쪽에 몰리면 빠르고, 오른쪽에 몰리면 늦습니다. 양쪽으로 넓게 흩어지면 평균이 0에 가까워도 박이 흔들릴 수 있습니다. 쉰 자리에는 점수가 매겨지지 않습니다.

## DAW에서 연습하기

Windows x64와 macOS에서 **VST3 오디오 이펙트**를 지원하는 DAW가 필요합니다. Logic Pro와 GarageBand용 AU는 포함하지 않습니다.

1. 위 설치 안내대로 VST3를 설치한 뒤 DAW를 다시 열어 플러그인을 검색하세요.
2. 베이스를 연결한 오디오 트랙의 **이펙트 슬롯**에 **BeatVernier**를 추가하세요. 입력 모니터링을 켜고 필요하면 녹음 대기도 켭니다. 연습 중에는 플러그인 창을 열어 두세요.
3. **곡에 맞춰 연습**하려면 **DAW** 모드에서 프로젝트를 재생하세요. DAW가 보내는 템포와 재생 위치를 기준으로 판정합니다.
4. **자체 클릭으로 연습**하려면 하단 **+ CLICK**을 누르세요. 프로젝트가 정지한 상태에서도 DAW가 트랙 오디오를 계속 처리하면 클릭이 들립니다.

<details>
<summary>설치 후 플러그인이 안 보일 때 · REAPER 설정 예시</summary>

REAPER에서 Ctrl+P → Plug-ins → VST → Edit path list → Add로 `%LOCALAPPDATA%\Programs\Common\VST3`를 추가하고 **Re-scan**을 누르세요. 다른 DAW에서는 해당 제품의 VST3 검색 경로와 재검색 방법을 확인하세요.

</details>

RC2에는 자체 클릭이 있는 **BeatVernier** 하나가 들어 있습니다. 기존 프로젝트에서 **BeatVernier Click**을 사용했다면 그 플러그인도 유지하세요. **실시간 녹음이나 렌더 전에는 자체 클릭을 끄세요.** 트랙 출력에 클릭이 섞일 수 있습니다.

[Windows 소리 설정](windows/START-HERE-KO.txt) · [VST3 설치와 출력 설정](windows/VST3-KO.txt) · [Click 설치](windows/Click-KO.txt) · [macOS 독립 앱](macos/README-KO.md) · [Linux 빌드](docs/build.md)

## 다음에 해 볼 연습

| 연습 목표 | 설정 방법 |
|---|---|
| 첫 박만 듣고 한 마디 유지하기 | 상단 **1**을 Shift와 함께 클릭 |
| 클릭이 사라져도 템포 유지하기 | 설정 → 리듬 → **GAP**. 네 번째 마디마다 클릭이 쉽니다. |
| 스윙의 느낌 바꿔 보기 | 하단 **SWING** 선택 후 리듬 탭에서 55~67% 조절. 가운데를 누르면 2:1로 복귀합니다. |
| 조금 뒤에 붙여 연주하기 | **TARGET +10 ms**로 설정하면 박보다 10 ms 뒤에 친 음이 0 ms로 표시됩니다. |

## 기록 남기기

연습을 마치면 **옵션 → 결과 요약 · 내보내기**에서 CSV, Markdown, 텍스트를 저장하거나 AI 코칭용 질문을 복사하세요. 새 연습을 시작하거나 플러그인 창을 닫기 전에 저장하세요.

[연습 추이 도구](tools/trends.html)를 컴퓨터에 저장해 브라우저로 열고 CSV 여러 개를 선택하면 주별로 정박률과 흔들림을 비교할 수 있습니다. 원음은 저장하지 않으며 기록은 자동으로 전송되지 않습니다.

[자세한 사용법](docs/guide.md) · [연주 피드백 양식](docs/feedback.md) · [문제 신고](https://github.com/beomsangkim/BeatVernier/issues/new)

## 개발과 검증

녹음 파형을 매번 확대하지 않고도 방금 친 음의 위치를 확인하려고 만들었습니다. 현재 Windows 독립 앱과 VST3 플러그인의 실연주를 검증하는 단계입니다. macOS는 실제 장치에서 확인이 필요합니다.

<details>
<summary>구현 방식, 테스트 결과와 출처</summary>

C++20으로 만든 [분석 코어](Timing.h)가 입력에서 음의 시작점을 찾아 기준 박과 비교합니다. Windows 독립 앱은 약 340 KiB, VST3는 약 292 KiB입니다. 플러그인이 호스트에 보고하는 추가 지연은 0샘플이며, 장치와 드라이버의 지연은 남습니다.

[개발 배경과 검출기 평가](docs/background.md) · [버전별 검증 결과](docs/validation.md) · [소스 빌드](docs/build.md) · [의존성](cmake/Dependencies.cmake)

실연주 검증에 사용한 [IDMT-SMT-Bass-Single-Track](https://doi.org/10.5281/zenodo.7544099)(Jakob Abeßer, Fraunhofer IDMT)과 [Guitar-TECHS](https://zenodo.org/records/14963133)(Hegel Pedroza 외, ICASSP 2025, `CC BY 4.0`)를 공개해 주신 연구진께 감사드립니다. 원본 녹음과 주석은 배포하지 않습니다.

</details>

[Apache 2.0](LICENSE) · [한글 글꼴 라이선스](docs/Hangul-OFL.txt)
