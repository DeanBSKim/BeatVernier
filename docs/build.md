# 소스에서 빌드하기

[프로젝트 소개](../README.md) · [사용법](guide.md) · [검증 절차](validation.md)

## Windows x64 독립 앱

[한국어 테스트 안내](../windows/START-HERE-KO.txt)와 [피드백 양식](../windows/FEEDBACK-KO.txt)을 참고한다. Windows 10·11 x64용 테스트 빌드는 공통 분석 코어와 픽셀 화면을 사용한다. Win32 GDI와 ASIO 또는 WASAPI 공유 모드로 실행하며 입력은 Live 측정 시에만 연다. 화면 메뉴에서 장치와 1배 또는 2배 크기를 선택한다. Live에서 선택적으로 DI 모니터링과 클릭음을 재생한다. ASIO는 시스템에 등록된 64비트 드라이버를 사용한다. 드라이버와 ASIO SDK를 배포하지 않는다.

실행 시 자동 검사 후 F8로 이상 시점을 표시하고 F9로 해당 실행의 로그 폴더를 연다. 로그는 `%LOCALAPPDATA%\BeatVernier\Logs` 아래에 생성된다. 원음은 저장하지 않으며 파일은 자동 전송되지 않는다. Linux에서는 이 로그 기능을 사용하지 않는다.

Visual Studio 2022의 C++ 데스크톱 개발 도구, Windows SDK, CMake 3.24 이상을 설치한 뒤 프로젝트 루트에서 아래 명령을 실행한다. 이 경로는 아직 실제 Windows에서 검증하지 않았다. 별도 iPlug2 다운로드가 필요하지 않다.

```powershell
cmake -S . -B build/win -G "Visual Studio 17 2022" -A x64
cmake --build build/win --config MinSizeRel
ctest --test-dir build/win -C MinSizeRel --output-on-failure
.\build\win\out\MinSizeRel\BeatVernier.exe
```

### Windows x64 VST3 옵션

위 구성 명령에 `-DBV_WINDOWS_VST3=ON`을 추가하면 독립 앱과 VST3를 함께 빌드한다. 기본값은 OFF다. ON일 때 처음 한 번 Steinberg의 MIT 라이선스 pluginterfaces를 고정된 버전으로 받아 SHA-256을 확인한다. 이미 가지고 있다면 `-DBV_VST3_SDK=경로`로 pluginterfaces의 상위 폴더를 지정한다. 빌드 후 `out`의 실행 파일 옆에 있는 `BeatVernier.vst3` 폴더 전체와 `pluginterfaces/LICENSE.txt`를 배포한다. [설치 안내](../windows/VST3-KO.txt)

자동 테스트는 독립 앱 자체 검사와 ASIO 모의 시험을 실행한다. VST3를 활성화한 경우 창을 만들 수 있는 세션에서 시험용 호스트로 실제 모듈을 로드한다.

### REAPER용 BeatVernier Click

일반 플러그인과 Click 버전은 같은 소스를 사용하지만 파일명과 VST3 클래스 ID가 다릅니다. Click을 쓰던 프로젝트의 경우 별도 대상인 `BeatVernier-click`을 빌드합니다. 이 대상은 기본 빌드에 포함되지 않습니다.

```powershell
cmake -S . -B build/win -G "Visual Studio 17 2022" -A x64 -DBV_WINDOWS_VST3=ON
cmake --build build/win --config MinSizeRel
cmake --build build/win --config MinSizeRel --target BeatVernier-click
ctest --test-dir build/win -C MinSizeRel --output-on-failure
.\build\win\windows\MinSizeRel\vst3_host.exe .\build\win\out\MinSizeRel\BeatVernierClick.vst3\Contents\x86_64-win\BeatVernierClick.vst3 "BeatVernier Click"
```

직접 빌드했다면 REAPER를 닫고 `build/win/out/MinSizeRel/BeatVernierClick.vst3` 폴더 전체를 복사합니다. 사용자별 경로는 `%LOCALAPPDATA%\Programs\Common\VST3`이며 없으면 만듭니다. REAPER의 **Preferences → Plug-ins → VST**에 해당 경로를 추가한 뒤 다시 검색합니다. [Click 패키지 안내](../windows/Click-KO.txt)의 설치 스크립트는 패키지에 맞춰 준비된 파일입니다. 소스의 `windows/Install-VST3.cmd`는 일반판 파일명을 사용합니다.

배포할 때는 프로젝트 LICENSE, [한글 비트맵 라이선스](Hangul-OFL.txt), VST3 인터페이스 라이선스와 사용한 도구 모음의 런타임 라이선스를 함께 확인합니다.

### MinGW-w64 크로스 빌드

Windows x64 테스트 파일은 MinGW-w64 GCC 14의 POSIX 스레드 버전으로 크로스 컴파일했다. Wine 10에서 자동 검사와 가상 입력으로 기동 및 중지, 로그 생성을 확인했다. v0.5.1 실행 파일은 Windows에서 Scarlett Solo 4세대와 함께 시험했다. Visual Studio 빌드는 아직 미검증이다.

```sh
cmake -S . -B build/win64 -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix \
  -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres
cmake --build build/win64
```

## Windows 통합 설치 파일

Debian에서 MinGW-w64 POSIX와 NSIS 3.11을 설치한 뒤 실행합니다. 설치기는 현재 사용자 계정에만 설치합니다.

```sh
cmake -S . -B build/win64 -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix -DCMAKE_BUILD_TYPE=MinSizeRel -DBV_WINDOWS_VST3=ON
cmake --build build/win64
bash packaging/windows.sh
```

결과물은 `build/win64/out/BeatVernier-Setup.exe`입니다. 토끼 원본을 변경하면 빌드 전에 `python3 packaging/icons.py windows`로 아이콘을 갱신하세요.

## macOS 독립 앱과 VST3

macOS 12 이상에서 최신 Xcode Command Line Tools를 설치한 뒤 저장소 루트에서 실행합니다.

```sh
bash macos/build.command
# VST3와 DMG까지 만들 때 CMake와 인터넷 연결 필요
bash macos/vst3.command
```

두 번째 스크립트는 VST3 화면 연결과 오디오 처리를 검사하고 앱과 플러그인을 `build/mac/BeatVernier.dmg`로 묶습니다. 로컬 서명만 적용하며 Apple 공증과 AU는 포함하지 않습니다. [입력 설정](../macos/README-KO.md)

[macOS 자동 빌드](https://github.com/beomsangkim/BeatVernier/actions/workflows/macos.yml)에서도 같은 스크립트를 사용합니다. 성공한 실행의 Artifacts에서 `BeatVernier-universal`을 받고 안쪽 `BeatVernier-macOS.zip`을 풀면 앱이 나옵니다. 공증되지 않은 앱이라 실행이 제한되면 위 절차로 직접 빌드하세요.

## Linux 빌드

검증한 환경은 Debian 13 x86_64, GCC 14.2, CMake 3.31.6, Ninja 1.13.2, X11(TrueColor 24/32비트)이다. 픽셀 편집기는 XCB로 변경된 영역만 전송한다. 독립 앱의 메뉴와 환경설정은 iPlug2의 기본 UI를 유지해 GTK 및 GL 라이브러리가 여전히 필요하다. 프로젝트 루트에서 실행한다.

```sh
sudo apt-get install build-essential cmake ninja-build pkg-config python3 \
  libgtk-3-dev libfreetype-dev libfontconfig-dev libasound2-dev \
  libjack-jackd2-dev libpulse-dev libgl-dev libx11-dev libx11-xcb-dev \
  libxcb1-dev libxi-dev libxext-dev libxrender-dev libxrandr-dev \
  libxfixes-dev libxcursor-dev
cmake -S . -B build/pixel -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build/pixel -j4
ctest --test-dir build/pixel -V
./build/pixel/out/BeatVernier
```

첫 구성 시 codeload.github.com에서 iPlug2 및 SDK 소스를 받아 SHA-256을 확인한다. 이미 SDK가 구성된 iPlug2를 사용하려면 CMake에 `-DIPLUG2_DIR=/absolute/path/to/iPlug2`를 전달한다. 다른 SDK 리비전으로 변경할 때는 새 빌드 디렉터리를 사용한다.

출력은 `build/pixel/out/`에 생성된다. 바이너리 묶음에서는 압축을 풀고 `./BeatVernier`를 실행한다. CLAP은 `BeatVernier.clap` 파일을, VST3는 `BeatVernier.vst3` 디렉터리 전체를 사용한다. DAW에 자동으로 설치하지 않는다. 1배와 2배 빌드는 같은 플러그인 ID를 쓰므로 둘 중 한 버전만 설치한다.

- 픽셀 크기는 빌드할 때 `-DBV_SCALE=1`부터 `-DBV_SCALE=6`까지 정수로 지정한다. 기본 1배는 640×360, 2배는 1280×720이다. 실행 중 크기 조절은 지원하지 않는다.
- 기존 NanoVG UI는 별도 빌드 디렉터리에서 `-DBV_PIXEL=OFF`를 지정한다. 이때만 독립 앱과 CLAP 파일 옆에 각자의 `.resources` 폴더를 유지한다.

MinGW GCC의 MinSizeRel 빌드는 ld.lld가 있으면 동일 코드 병합을 사용합니다. 이번 RC는 GCC 14와 LLD 19로 검증했습니다. 다른 링커를 사용하려면 CMake 구성 시 `-DBV_LLD=OFF`를 지정합니다.
