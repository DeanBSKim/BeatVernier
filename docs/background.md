# BeatVernier 개발 배경과 검출기 평가

[소개와 사용법](../README.md) · [버전별 검증 결과](validation.md)

## 개발 배경과 피드백

베이스의 저음이 길게 남는 구간에서는 다음 음의 약한 어택을 놓치기 쉽습니다. 소리를 듣고 바로 고치고 싶은데 매번 녹음 파형을 확대하면 연습 흐름이 끊깁니다. BeatVernier는 연주 중에도 방금 친 음과 최근 8타를 확인할 수 있도록 만들었습니다.

| 연주자가 겪은 문제 | 반영한 변경 |
|---|---|
| 노트북 마이크가 주변 소리에 반응하고 여음이 중복 검출됨 | 3초 소음 측정, MIC·DI 감도 분리, 여음 억제 및 분석 채널 선택 |
| 독립 앱에서 베이스가 늦게 들림 | ASIO 입력 콜백에서 바로 모니터 출력. 판정용 드라이버 지연 보정과 유선 루프백 측정 추가 |
| BPM과 세부 박 변경이 화면과 소리에 일치하지 않음 | 오디오 위치로 상단 박 표시를 갱신하고 네 박 카운트인 추가 |
| REAPER 정지 중 신호가 들어와도 입력이 보이지 않음 | 입력 미터와 DAW 채점을 분리하고 플러그인 자체 클릭 및 출력 표시 추가 |
| 정박에만 맞추는 연습은 실제 연주와 거리가 있음 | 상단 박 선택 15가지, 묵음 마디, 셋잇단음과 스윙 판정 추가 |

Scarlett Solo 4세대에서 **48kHz·64샘플 ASIO**로 연주한 사용자는 모니터 지연이 더 이상 느껴지지 않는다고 보고했습니다. 해당 세션의 드라이버 보고값은 입출력 합계 **7.875ms**였습니다. 실제 왕복 시간은 장치와 설정에 따라 달라지며, 채점 보정은 들리는 소리의 지연을 줄이지 않습니다.

[초기 연주자 평가](https://github.com/beomsangkim/BeatVernier/blob/3ecb4fde860ba7177b781a95ddb89f6b3869e234/docs/evaluation.md) · [UI 개편 피드백과 후속 진행](supervisor-feedback.md) · [전반적 개선 정리](improvements.md)

## 기술과 검증

- [C++20 분석 코어](../Timing.h)는 기준점에서 각 박의 샘플 위치를 직접 계산합니다. [타점 검출기](../Onset.h)는 저음과 320Hz 고역 통과 경로에서 어택을 찾고 중복 집계를 억제합니다.
- [클릭 엔진](../Playback.h)과 [DAW 동기화](../Reference.h)는 동일한 박자 기준을 사용합니다. Windows VST3는 클릭을 섞기 전에 원음을 분석하며 호스트에 추가 지연 0샘플을 보고합니다.
- [640×360 픽셀 화면](../ui/PixelView.h)은 16색과 내장 글꼴을 사용합니다. 최근 MinGW 빌드(`MinSizeRel`)의 실행 파일은 약 340KiB(347,648B), Windows VST3 모듈은 약 292KiB(298,496B)입니다. 압축 전 크기이며 문서와 라이선스는 제외했습니다.
- [검증 기록](validation.md)에 합성 신호, 가상 호스트, 실연주 DI 벤치마크와 실제 연주 피드백을 구분했습니다. 세션 결과 내보내기(`CSV`/`MD`/`TXT`/`AI 복사`)는 Windows 독립 앱·VST3와 macOS 독립 앱에 반영되어 있으며, 실연주 DI 검증 상세 내용은 아래 절을 참고하세요.

## 실연주 베이스 DI 검증 및 감사의 말 (IDMT-SMT-Bass-Single-Track)

> `1.0.0-rc2`(`3ebfa59`)에서 0.9 연타 검출 규칙을 포함해 재측정했으며 `RAW` F1 `98.68%`, `−12 dBFS` `97.20%`, `−6 dBFS` `96.89%`로 회귀가 없음을 확인했습니다.

### 활용 방식
외부 공개 평가 데이터셋 **IDMT-SMT-Bass-Single-Track**(17개 모노 일렉트릭 베이스 단선율, 총 948타; 핑거 `FS`·피크 `PK`·뮤트 `MU`·슬랩 썸 `ST`·슬랩 플럭 `SP` 및 데드노트 `DN`·하모닉스 `HA`·슬라이드 `SL`·비브라토 `VI`·벤딩 `BE` 포함)을 오프라인 성능 검증에 사용했습니다.

- 라이선스 준수를 위해 오디오·XML·PDF 원본 파일은 저장소에 **일체 포함·재배포하지 않았습니다.**
- 데이터셋을 별도로 내려받은 폴더에 대해 `python3 tools/bench_idmt.py <IDMT-SMT-BASS-SINGLE-TRACKS>`로 동일한 측정을 재현할 수 있습니다.
- 원본 WAV(`RAW`, 피크 약 −25.6~−15.0 dBFS)뿐 아니라 실제 오디오 인터페이스 DI 게인 환경(**−12 dBFS**, **−6 dBFS** 피크 정규화)까지 기본 게이트 **−36 dB**, 매칭 창 `[−50, +100] ms`로 측정했습니다.

### 개선 방법 ([Onset.h](../Onset.h))
- **발견한 문제:** 기존 고정 −36 dB 게이트는 정상 DI 게인(−12~−6 dBFS)에서 연주 피크보다 24~30 dB 아래에 놓여, 서스테인 중 재트리거·피킹 직전 손가락 접촉·왼손 릴리스 잡음까지 타점으로 오인(`−6 dBFS` 기준 오검출 152건)하는 문제가 있었습니다.
- **적용한 개선:**
  1. 시정수 **1.5초**로 감쇠하는 연주 피크(`recentPeak`)를 추적해 대역별 동적 하한(`원입력 0.16×` / `광대역 0.12×` / `고역 0.05×`)을 적용했습니다.
  2. 극성 반전 차단용 원입력 **1 ms** 확인창은 유지하되, 별도 **4 ms 강신호 확인창**을 추가해 31 Hz 저음 B 제로크로싱 구간에서 트랜지언트가 지연되지 않도록 보호했습니다.
  3. 고역 경로 지속음 배수를 `1.15× → 1.60×`, 적응 평균 배수를 `3.5× → 4.0×`로 상향해 서스테인 중 오검출을 줄였습니다.
  - 이를 통해 −14/−16 dB 고스트 노트 검출, 3초 무음 후 −30 dBFS 약음 복귀, 기존 0.15/0.60 ms 합성 정확도([`tests/onset.cpp`](../tests/onset.cpp))를 모두 유지했습니다.

### 검증 결과 요약 (개선 전 `213a01f` → 개선 후 `68d558e`, −36 dB 게이트)

| 게인 | F1 (개선 전 → 후) | FP (오검출) | Miss (누락) | 변화 |
|---|---:|---:|---:|---:|
| RAW | 98.58% → **98.68%** | 18 → **13** | 9 → 12 | F1 +0.10%p / FP −27.8% |
| −12 dBFS | 95.68% → **97.20%** | 79 → **42** | 6 → 12 | F1 +1.52%p / FP −46.8% |
| −6 dBFS | 92.05% → **96.89%** | 152 → **47** | 10 → 13 | F1 +4.84%p / FP −69.1% |

- `−6 dBFS` 기준 데드노트(`28/28`), 하모닉스(`32/32`), 슬라이드(`20/20`), 비브라토(`31/31`), 벤딩(`8/8`), 슬랩 플럭(`50/50`) **100%** 재현율을 유지했으며, 고립 노트의 물리 파형 15% 상승 시점(`t15%`) 기준 중앙값은 **`−0.70 ~ +0.06 ms`**입니다. 주법별 세부 표와 XML 양자화 유의사항은 [검증 결과](validation.md)에 정리되어 있습니다.

### 감사의 말 및 출처 (Acknowledgements & Attribution)
실제 일렉트릭 베이스 연주 녹음과 정밀한 주법·표현 주석 데이터를 공개 평가용으로 제공해 주셔서, 오픈소스 오디오 도구의 현실적인 검증과 품질 개선에 큰 도움을 주신 **Jakob Abeßer**님과 **Fraunhofer IDMT** 연구진께 진심으로 감사드립니다.

- **데이터셋 출처:** Jakob Abeßer (Fraunhofer IDMT), *IDMT-SMT-Bass-Single-Track Dataset*, Zenodo, DOI: [10.5281/zenodo.7544099](https://doi.org/10.5281/zenodo.7544099) (Zenodo 표기 `CC BY-NC-ND 4.0`, 배포 PDF 내 `CC BY-SA 4.0`; 본 저장소는 원본 오디오·주석 파일을 재배포하지 않으며 공개 성능 평가 목적으로만 사용했습니다.)
- **인용 논문:** J. Abeßer, P. Kramer, C. Dittmar, G. Schuller, *"Parametric Audio Coding of Bass Guitar Recordings using a Tuned Physical Modeling Algorithm"*, Proceedings of the 16th International Conference on Digital Audio Effects (DAFx-13), 2013.

## 일렉기타 실연주 검증 및 감사의 말 (Guitar-TECHS)

`1.0.0-rc2`에서 외부 공개 **Guitar-TECHS** 데이터셋(`P1_scales`, `P1_techniques`, `P3_music`, DI 및 앰프 마이크)으로 일렉기타 성능을 검증하고, 별도 모드 전환 없이 동작하는 **조건부 1.8 kHz 피킹 대역**을 [`Onset.h`](../Onset.h)에 추가했습니다. 원본 녹음과 MIDI는 저장소에 포함하지 않으며, [`tools/bench_guitar_techs.py`](../tools/bench_guitar_techs.py)로 재현할 수 있습니다.

- **조건부 동작:** `320 Hz` 이상 서스테인이 광대역 대비 크게 남아 있을 때(`transient.background >= 0.45 * wide.background && transient.sustained >= 0.10 * recentPeak`)만 1.8 kHz 4차 HPF 피킹 경로가 자동 개입해, 저음역 베이스의 오검출 방어를 해치지 않습니다.
- **베이스(IDMT-SMT-Bass) 유지:** `RAW` `98.68%`, `−12 dBFS` `97.20%`, `−6 dBFS` `96.79%`(`PK` `162/162` 100%).
- **120 BPM 스케일(`P1_scales`, 12키, `dedup`):** DI F1 **`95.25%`**(Rec `98.9%`, IOI 중앙값 `498.00 ms`), 앰프 마이크 F1 **`96.35%`**(Rec `98.7%`).
- **주법(`P1_techniques`, 5종):** 2밴드 RC2와 동일하게 `PalmMute` F1 **`99.28%`**(FP `0`), `Vibrato` **`97.78%`**, `PinchHarmonics` **`95.95%`**, `Harmonics` **`87.27%`**(FP `0`).
- **자유 실전 연주(`P3_music`, 12곡):** DI `716 → 784타`(F1 **`62.26% → 65.88%`**, +3.62%p), 앰프 마이크 `712 → 766타`(F1 **`61.91% → 64.81%`**, +2.90%p). 세부 비교 표는 [검증 결과](validation.md)에서 확인할 수 있습니다.

실제 일렉기타 DI·앰프 마이크 녹음과 주법별 주석을 `CC BY 4.0`으로 공개해 주셔서 실기 테스트에 앞선 객관적 검증을 가능하게 해 주신 **Hegel Pedroza, Termeh Taheri, Wallace Abreu, Ryan M. Corey, Iran R. Roman** 연구진께 진심으로 감사드립니다.

- **데이터셋 출처:** *Guitar-TECHS*, Zenodo, [10.5281/zenodo.14963133](https://zenodo.org/records/14963133) (`CC BY 4.0`, 원본 오디오·MIDI·영상 미재배포)
- **인용 논문:** H. Pedroza, W. Abreu, R. M. Corey, I. R. Roman, *"Guitar-TECHS: An Electric Guitar Dataset Covering Techniques, Musical Excerpts, Chords and Scales Using a Diverse Array of Hardware"*, IEEE ICASSP 2025.
