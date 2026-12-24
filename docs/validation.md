# 검증 절차와 측정 결과

[프로젝트 소개](../README.md) · [빌드](build.md) · [사용법](guide.md)

## Windows 독립 앱

일반 실행에서는 자동 검사 결과와 실행 상태가 `session.log`에 남고, `hits.csv`에는 Live 측정값만 들어간다. 기기 없이 CSV 생성까지 시험하려면 실행 파일이 있는 폴더에서 다음 명령을 사용한다.

```powershell
.\BeatVernier.exe --self-test
explorer.exe "$env:LOCALAPPDATA\BeatVernier\Logs"
```

새 폴더의 `session.log`에서 `offline_check synthetic_csv=yes`와 `SELFTEST PASS`를 확인한다. 이때 `hits.csv`에는 44.1, 48, 96kHz에서 각각 세 개씩 총 9개의 시험 타점이 기록된다. 각 묶음의 편차는 0, −5, +8ms이며 샘플 단위 반올림 때문에 미세한 차이가 생길 수 있다.

MinGW-w64로 빌드한 x64 실행 파일은 286,208바이트였다. Wine 10에서 자동 검사와 가상 입력, F8 표시, F9 폴더 열기, 입력 장치가 없을 때의 오류 기록을 확인했다. 실제 장치로 시험할 때는 [Windows 테스트 안내](../windows/START-HERE-KO.txt)를 참고한다.

## Linux 자동 테스트

[Linux 빌드](build.md)를 마친 뒤 프로젝트 루트에서 실행한다.

```sh
ctest --test-dir build/pixel --output-on-failure
```

## Linux 테스트 호스트

CTest는 픽셀 UI의 그리기와 버튼 전환, CLAP과 VST3 모듈 로딩 및 스테레오 통과, VST3 타이밍 정보 요청, 24시간 분량 그리드 28,062,783개, 1~1024프레임 입력, 오프셋 적용 순서, 44.1/48/96kHz 지연 추정, 불안정한 반환 신호, 재생 정지·루프·템포 변경을 검사한다. 최소 VST3 호스트의 IRunLoop 경고는 GUI 이벤트 루프 미제공으로 발생한다.

X11에서 다음 두 명령으로 픽셀 편집기를 두 차례 표시해 창 크기와 실제 그리기 여부를 검증한다. CTest는 X 서버 없이 실행할 수 있도록 이 단계와 분리했다.

```sh
./build/pixel/probe clap "$PWD/build/pixel/out/BeatVernier.clap" --smoke
./build/pixel/probe vst3 "$PWD/build/pixel/out/BeatVernier.vst3/Contents/x86_64-linux/BeatVernier.so" --smoke
```

X11 화면에서 다음 명령으로 CLAP 편집기를 연다. 테스트 호스트는 장치를 열지 않고 메모리 버퍼에 수치 입력을 전달한다.

```sh
./build/pixel/probe clap "$PWD/build/pixel/out/BeatVernier.clap" --sync
```

화면이 열리면 1.5초 안에 DAW → Measure delay를 누른다. 5회 측정 후 +10.0ms가 표시되면 6초 전에 Start를 누른다. 100 BPM에서 마지막 타점은 +4.0ms, 평균은 +3.1ms, ±10ms 이내는 5/8이다. [README의 화면](preview.png)은 이 과정에서 캡처했다. `--sync` 대신 `--editor`로 실행하면 First hit 모드에서 5초 안에 Start를 눌러 이전 버전과 같은 검증을 할 수 있다.

## 0.3.1 검출 시험

`ctest --test-dir build/pixel -V -R onset`으로 수치 시험을 반복할 수 있다. 31~110Hz의 감쇠 성분 6종, 위상 12종, 양·음 극성, 44.1/48/96kHz를 조합했다. 1~1024프레임 중 하나를 각 조건에 배정했다. 시작 50ms를 제외하고 뒤에 넣은 약한 신호를 한 번만 검출하는지 검사한다.

| 수치 입력 | 결과 | 최대 검출 시점 오차 |
|---|---:|---:|
| 한 샘플 펄스 | 432/432 | 0ms |
| 0.15ms 상승 | 432/432 | 0.046ms 이하 |
| 0.60ms 상승 | 432/432 | 0.344ms 이하 |
| 여음만 유지 또는 갑자기 차단 | 864건 중 추가 검출 0건 | — |
| 임계값 아래의 의사 난수 | 144건 중 검출 0건 | — |

이 결과는 정해진 수치 입력의 시작 위치와 검출 시점 차이다. 실제 베이스 연주 정확도나 장치 지연을 나타내지 않는다.

## Linux 용량과 자원 사용량

두 UI 모두 같은 소스와 GCC 14.2의 MinSizeRel 빌드를 사용했다. 파일 크기는 압축 전이며 기존 버전에는 형식별 Roboto 파일 145,348바이트를 포함했다. 시스템 공유 라이브러리, 문서, 라이선스는 제외했다.

| 형식 | 기존 UI 본체와 폰트 (바이트) | 픽셀 UI 본체 (바이트) | 감소율 |
|---|---:|---:|---:|
| 독립 앱 | 2,547,636 | 2,086,096 | 18.1% |
| CLAP | 1,203,148 | 733,192 | 39.1% |
| VST3 | 843,468 | 369,344 | 56.2% |

분석 코어 단독으로 스테레오 128프레임씩 120초 분량을 처리한 벽시계 시간의 비율은 48kHz에서 0.031% → 0.082%, 96kHz에서 0.060% → 0.155%였다. 이 Linux 환경에서 0.3.0과 0.3.1을 각각 3회 실행한 중앙값이다. 드라이버나 화면 처리 시간은 포함하지 않는다.

```sh
g++ -Os -std=c++20 -I. tests/benchmark.cpp -o build/pixel/benchmark
./build/pixel/benchmark
```

아래 앱 전체 CPU와 메모리 수치는 0.3.0 최초 픽셀 UI로 측정했다.

| 데모 상태 | 기존 UI CPU | 픽셀 UI CPU | 기존 UI RSS | 픽셀 UI RSS |
|---|---:|---:|---:|---:|
| Eco refresh | 5.97% | 0.60% | 87.24 MiB | 18.26 MiB |
| Smooth motion | 47.99% | 1.20% | 87.14 MiB | 18.26 MiB |
| Pause | 0.40% | 0.60% | 87.18 MiB | 18.26 MiB |

픽셀 UI의 RSS는 18.09~45.53 MiB, 기존 UI는 87.00~87.54 MiB 범위였다. 일시정지하면 픽셀 편집기는 창 이벤트나 종료 요청까지 대기한다. 앱 전체의 일시정지 CPU 중앙값은 기존보다 0.20%p 높았다. 5초 측정 시 CPU 시간 한 틱(10ms)에 해당하는 차이다.

`python3 tests/measure.py <PID>`로 Demo의 Eco refresh, Smooth motion, Pause 순서로 독립 앱 프로세스만 측정했다. 모드마다 5초간 평균을 내고 세 번 실행한 값의 중앙값을 사용했다. CPU 100%는 한 코어다. RSS는 프로세스가 물리 메모리에 올린 페이지의 합으로 공유 메모리도 포함한다.

오디오 장치가 없는 Xvfb 환경에서 기존 UI는 760×565, 픽셀 UI는 640×360으로 실행했다. 렌더러와 해상도가 함께 바뀐 결과다. GPU가 있는 환경이나 실제 DAW의 부하와 다를 수 있다.
