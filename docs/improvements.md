# BeatVernier 전반적 개선 정리 및 로드맵

[프로젝트 소개](../README.md) · [연습 가이드](guide.md) · [검증 결과](validation.md) · [감독관 피드백](supervisor-feedback.md)

작성일: 2026-12-27 · 최종 갱신: 2027-01-01 (`main`)

이 문서는 v0.5.1 이후 완료된 UI·기능·검출기·검증·배포 개선 사항을 한눈에 정리하고, 남은 과제를 우선순위(`P0` → `P1` → `P2`)로 구분합니다.

---

## 1. 완료된 전반적 개선 타임라인 (v0.5.1 → 현재 `main`)

| 커밋/태그 | 단계 | 핵심 내용 |
|---|---|---|
| `955f823` | 픽셀 UI·UX 전면 개편 | Studio Graphite 16색 팔레트, 32×32 버니어 마스코트 토끼, 내장 12×12 한글·한영 전환, `F11` 전체화면, 3탭 설정 서랍, Blind Mode & 요약 리포트 |
| `87b6f4d`~`36fc79f` | v0.7.0 연습·오디오·플랫폼 확장 | 상단 1~4박 선택(15조합), 4박 카운트인, GAP(3+1), `1/8T`·`2:1` 스윙, 채널 분리, ASIO 자동 보정·루프백, `tools/di_check.cpp`, VST3 자체 클릭·AUX 3·4, macOS 독립 앱·CI |
| `892b67e` | v0.7.1 핫픽스 | `First hit` 카운트인 오작동 및 `Internal` 1박 Rush 누락/오판정 수정, 루프백 임계값 안정화, 0.7 하드코딩 영문 37건 한글화 + 리듬 프리셋 |
| `213a01f` | 세션 결과 내보내기 & AI 코칭 | 헤더 전용 [`Export.h`](../Export.h) — Excel UTF-8 BOM/CRLF `.csv`, Markdown `.md`, 텍스트 `.txt`, 원클릭 `AI 복사`, 폴더 열기 (Windows·VST3·macOS 전 플랫폼) |
| `68d558e` | 실연주 DI 검출기 개선 | **IDMT-SMT-Bass-Single-Track**(17트랙, 948타) 벤치마크, [`OnsetDetector`](../Onset.h) 동적 피크 플로어·4 ms 확인창, `di_check` 통계 옵션 & [`tools/bench_idmt.py`](../tools/bench_idmt.py) |
| `v1.0.0-rc1` | 1.0 RC1 그루브·상태 저장·추이 도구 | 스윙 비율 조절(`55~67%` + `2:1`), 목표 위치(`TARGET -15..+15 ms`), VST3 `getState`/`setState`(`BBV1`), 50 ms 연타 완화, [`tools/trends.html`](../tools/trends.html), [`README.en.md`](../README.en.md) |
| `v1.0.0-rc2` | 1.0 RC2 배포 패키징·일렉기타 보강 | Windows 한영 통합 설치기(`BeatVernier-Setup.exe`) & 토끼 아이콘, macOS Universal `.dmg`(앱+VST3), **Guitar-TECHS** 벤치마크 & 조건부 1.8 kHz 피킹 대역, PR #1 첫 연습 README 개편, GitHub Actions 자동 릴리스([`release.yml`](../.github/workflows/release.yml)) |
| 현재 `main` | 판정 기준 3단계 & HUD 색상 현실화 | `입문 ±20 / 보통 ±15(기본) / 정밀 ±10 ms` 실시간 재채점 프리셋, 평균·SD 색상 기준 현실화, `BBV2`(`BBV1` 호환) 상태 저장, 리포트/`trends.html` 기준 연동 |

### ① 픽셀 UI·UX 전면 개편 (`955f823`)
- **시각 디자인:** Studio Graphite 16색 인덱스 팔레트(WCAG AA 대비, Okabe-Ito 기반 색각이상 안전 Rush/Drag 분리 및 모양 이중 부호화 `◀` / `■` / `▶`)와 Beat 1에 반응하는 32×32 **버니어 마스코트 토끼** 로고 적용.
- **내장 한글 & 한/영 전환:** 외부 TTF 의존 없이 UI에 쓰이는 글자만 **12×12 비트맵**으로 추출·내장(Noto Sans CJK KR Regular, SIL OFL 1.1). 헤더 `한국어`/`EN` 원클릭 전환 및 설정 저장.
- **화면 & 연습 흐름:** 독립 앱 `F11` 전체화면·자유 리사이즈·16:9 레터박스, 설정 서랍, 연습 중 실시간 설정 변경, **눈감고 연습(Blind Mode)** 및 세션 종료 시 4박자 요약 리포트 추가.

### ② v0.7.0 리듬 연습·오디오 신뢰도·플랫폼 확장 (`87b6f4d`~`36fc79f`)
- **리듬 훈련:** 상단 1~4박 클릭 마스크(15개 조합), 4박 카운트인, GAP 묵음 마디(3+1), `1/8T` 셋잇단음 및 고정 `2:1` 스윙 판정 기준 분리.
- **오디오 신뢰도:** 단일 분석 채널 분리(`CH1`/`CH2`/`BOTH`), ASIO 드라이버 보고 지연 자동 보정, 유선 루프백 측정, 오프라인 검증 도구 [`tools/di_check.cpp`](../tools/di_check.cpp) 도입.
- **DAW & 플랫폼:** Windows VST3 자체 클릭 및 AUX 3·4 분리 출력, macOS CoreAudio 유니버설 독립 앱 소스 및 GitHub Actions 자동 빌드 구성.

### ③ v0.7.1 핫픽스 (`892b67e`)
- `First hit` 모드에서 카운트인이 잘못 동작하거나 `Internal` 모드에서 1박 Rush(−15 ms)가 누락·오판정되던 문제를 수정했습니다.
- 높은 게이트/낮은 볼륨 환경에서 유선 루프백 보정이 실패하지 않도록 임계값을 안정화했습니다(`0.12f` 클릭, `std::min(gate, 0.008f)`).
- v0.7.0의 하드코딩된 영문 37건을 한글화하고, 리듬 탭에 `2·4 백비트` / `1박만` / `전체 복귀` 프리셋을 추가했습니다.

### ④ 세션 결과 내보내기 & AI 코칭 연동 (`213a01f`)
- 헤더 전용 [`Export.h`](../Export.h)와 Windows/VST3/macOS 연동을 통해 요약 리포트 화면과 메뉴에서 **CSV(Excel UTF-8 BOM + CRLF)**, **Markdown(`.md`)**, **텍스트(`.txt`)**, **원클릭 `AI 복사` 프롬프트**, **저장 폴더 열기**를 지원합니다.

### ⑤ 실연주 DI 검출기 개선 (`68d558e`, `v1.0.0-rc2`)
- **IDMT-SMT-Bass-Single-Track**(Zenodo `7544099`, 17트랙, 948타, 원본 미포함)으로 [`OnsetDetector`](../Onset.h)를 검증해 시정수 1.5초 동적 피크 플로어, 4 ms 강신호 확인창, 고역 배수 조정을 적용했습니다.

| 게인 | 지표 | 개선 전 (`213a01f`) | 개선 후 (`68d558e`) | 변화 |
|---|---|---:|---:|---:|
| RAW | F1 / FP | 98.58% / 18 | **98.68% / 13** | +0.10%p / −27.8% |
| −12 dBFS | F1 / FP | 95.68% / 79 | **97.20% / 42** | +1.52%p / −46.8% |
| −6 dBFS | F1 / FP | 92.05% / 152 | **96.89% / 47** | +4.84%p / −69.1% |

- **Guitar-TECHS**(Zenodo `14963133`, `CC BY 4.0`, 원본 미포함) 검증을 통해 별도 모드 전환 없는 **조건부 1.8 kHz 4차 HPF 피킹 대역**을 추가했습니다. 베이스 `−6 dBFS` F1 **`96.79%`**(`PK` `162/162` 100%)를 유지하면서 `P3_music` F1은 DI **`62.26% → 65.88%`**, 앰프 마이크 **`61.91% → 64.81%`**로 개선됐습니다(상세 표는 [검증 결과](validation.md)).

### ⑥ 1.0 RC1 · RC2 배포 및 판정 기준 현실화
- **RC1:** 스윙 비율 `55~67%` 및 `TARGET -15..+15 ms`, VST3 `getState`/`setState`(`BBV1`), 50 ms 고역 연타 완화, [`tools/trends.html`](../tools/trends.html) 누적 추이 비교 도구, 영문 문서(`README.en.md`).
- **RC2:** Windows 한영 통합 설치기(`BeatVernier-Setup.exe`, NSIS), macOS Universal `.dmg`(독립 앱 + VST3), 토끼 아이콘, PR #1 첫 연습 README 개편, 태그 푸시 기반 [GitHub Actions 자동 릴리스](../.github/workflows/release.yml) 구축 및 `v1.0.0-rc2` Pre-release 게시.
- **판정 기준 3단계 & HUD 색상 보정 (`main`):** 밀리초 측정값은 유지한 채 **입문 ±20 / 보통 ±15(기본) / 정밀 ±10 ms** 선택 프리셋(실시간 재채점, 초기화 없음)과 현실화한 평균·SD 색상 기준을 추가했습니다. VST3 상태 포맷은 `BBV2`(16필드)로 확장하면서 기존 `BBV1`(15필드) 프로젝트와 하위 호환됩니다.

---

## 2. 자동 검증 현황

| 항목 | 현재 상태 |
|---|---|
| 독립 C++ 단위 테스트 | `timing`, `onset`(`guitarHighSustain` 포함), `playback`, `duplex`, `export`(3단계 프리셋 포함), `pixels`(실시간 프리셋 전환 포함) 통과 |
| Linux iPlug2 빌드 & `ctest` | 독립 앱 · CLAP · VST3 빌드 및 `ctest` 9/9 통과 (`clap`, `vst3`, `pixels`, `duplex`, `playback`, `onset`, `timing`, `export`, `sync`) |
| Windows x64 MinGW 빌드 | `BeatVernier.exe`, `BeatVernier.vst3`, `BeatVernierClick.vst3`, `BeatVernier-Setup.exe` 자동 빌드 (GitHub Actions [`release.yml`](../.github/workflows/release.yml)) |
| macOS Universal 빌드 | GitHub Actions `macos-15` 러너에서 `BeatVernier.app` + `BeatVernier.vst3` + `BeatVernier.dmg` 자동 빌드·서명 |
| `trends.html` 스크립트 | `node --check` 및 `±10 / ±15 / ±20 ms` 기준 전환 계산 검증 통과 |

---

## 3. 앞으로 남은 전반적 개선 과제 (우선순위 로드맵)

### P0 — 실기 하드웨어 검증 (최우선)
- **Windows 실연주 DI 체감 확인:** Scarlett Solo 등 실제 오디오 인터페이스에서 개선된 [`OnsetDetector`](../Onset.h)와 `보통 ±15 ms` 기본 판정 체감, 강약 고스트 노트 검출, 유선 루프백 실측값과 ASIO 보고값 차이를 확인합니다.
- **REAPER 실사용 검증:** RC2 VST3 자체 클릭, 상단 박 선택, AUX 3·4 분리 출력 라우팅, 프로젝트 저장·복원(`BBV2` / 기존 `BBV1`) 및 실시간/오프라인 렌더 동작을 확인합니다.
- **macOS 실기 검증:** 마이크 권한 승인, CoreAudio 입출력 지연, macOS VST3 호스트 로딩, 파일 내보내기 및 `AI 복사` 클립보드·Finder 열기를 실제 Mac에서 확인합니다.

### P1 — 연주자 실사용 보강
- **슬랩 썸(`ST`) 연타 검출 보강:** IDMT `−6 dBFS` 기준 `108/114`(`94.7%`)인 연속 썸 어택 구간을 추가 분석합니다.
- **기타 친구 실연주 피드백 반영:** `Guitar-TECHS`로 보강한 1.8 kHz 피킹 대역을 실제 일렉기타 연주(클린/크런치/드라이브, 픽·핑거)에서 확인합니다.

### P2 — 배포 신뢰도 및 환경 확장
- **코드 서명 및 Apple 공증:** Windows SmartScreen과 macOS Gatekeeper 경고 해소를 위한 코드 서명·공증 절차를 검토합니다.
- **추가 실연주 환경 검증:** 5현 로우 B(`30.87 Hz`) 실녹음, 컴프레서/액티브 프리앰프가 걸린 DI 신호, 험/접지 잡음 환경에서의 안정성을 추가로 검증합니다.
- **CI 중복 대기 정리:** [`macos.yml`](../.github/workflows/macos.yml)의 `push` 트리거에서 `v*` 태그를 제외해 릴리스 시 macOS 러너 중복 대기를 줄입니다.

