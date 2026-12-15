# OBS 이미지 소스 일괄 관리

**제작자 SunjooAn · v2.0.0 · OBS 33 Windows x64**

현재 장면 모음의 일반 이미지와 비동기 이미지를 OBS 실행 중에 바꿀 수 있습니다. **도구 → 이미지 소스 일괄 관리**에서 소스 하나를 선택하거나 전체를 한꺼번에 바꿉니다. 같은 이미지를 여러 장면이나 그룹에서 참조하면 모두 바뀝니다.

[관리자 v2.0.0 ZIP 다운로드](https://github.com/sunjoo1968-design/obs-image-source-converter/releases/download/manager-v2.0.0/OBS-Image-Source-Manager-v2.0.0-OBS33-Windows-x64.zip)

## 설치

1. 플러그인을 설치할 때 한 번 OBS를 종료합니다.
2. 기존 `xObsAsyncImageSource`가 있다면 동봉한 수정판으로 교체합니다. 예전 설치 경로에도 같은 플러그인이 있다면 기존 설치본을 제거해 중복 로드를 방지합니다.
3. ZIP 안의 `plugins` 폴더를 다음 위치에 복사합니다.

   | OBS 설치 방식 | 복사할 위치 |
   | --- | --- |
   | 일반 설치 | `%ProgramData%\obs-studio\` |
   | 포터블 설치 | `bin`과 `core`가 있는 OBS 폴더 |

   복사한 경로에는 `plugins\sunjoo-image-source-manager\sunjoo-image-source-manager.dll`과 `plugins\xObsAsyncImageSource\xObsAsyncImageSource.dll`이 있어야 합니다.

4. OBS를 열고 **도구 → 이미지 소스 일괄 관리**를 선택합니다.

## 변환과 원복

| 버튼 | 동작 |
| --- | --- |
| **선택 → 비동기** | 선택한 일반 이미지를 비동기로 바꿉니다. |
| **전체 → 비동기** | 현재 장면 모음의 모든 일반 이미지를 비동기로 바꿉니다. |
| **선택 → 일반**, **전체 → 일반** | 선택한 비동기 이미지 또는 비동기 이미지 전체를 일반 이미지로 되돌립니다. |
| **직전 변환 되돌리기** | 현재 장면 모음에서 직전 작업으로 바뀐 소스만 이전 유형으로 되돌립니다. |
| **백업 폴더** | 각 작업 직전에 저장한 장면 모음 JSON을 엽니다. 전체 상태 복구가 필요하면 OBS의 **장면 모음 → 가져오기**에서 해당 JSON을 선택합니다. |

OBS에 평소처럼 이미지를 드래그해 추가한 후 원하는 버튼을 누르면 됩니다. 변환 결과는 실행 중인 OBS에 즉시 적용되고 장면 모음에 저장됩니다. 도구 창이 이미 열려 있었다면 **새로고침**으로 방금 추가한 이미지를 목록에 표시할 수 있습니다.

변환에는 대상 유형의 새 OBS 소스가 사용됩니다. 이름·이미지 경로·필터 설정·장면 항목 ID·배치·그룹·표시 설정을 가져오며, 소스 자체의 내부 UUID는 새로 할당됩니다. 외부 도구가 이미지 소스의 UUID를 저장해 쓰는 경우에는 변환 후 해당 소스를 다시 지정해야 합니다.

## 구성과 출처

- **이미지 소스 일괄 관리 v2.0.0**은 SunjooAn의 OBS 도구 메뉴 플러그인입니다.
- **xObsAsyncImageSource v1.2.2**는 YorVeX의 최신 정식판 v1.2를 바탕으로 SunjooAn이 한글 등 UTF-8 경로 복사와 변환 중 이미지 로더의 수명을 수정한 빌드입니다. 기존 비동기 이미지 소스 ID를 사용합니다. [YorVeX 원본 릴리스](https://github.com/YorVeX/xObsAsyncImageSource/releases/tag/v1.2)
- 검증 대상은 OBS Studio **33.0.3** Windows x64입니다. [OBS Studio 33.0.3 공식 릴리스](https://github.com/obsproject/obs-studio/releases/tag/33.0.3)

## 소스 빌드

관리 플러그인은 Visual Studio 2022 C++ 빌드 도구, OBS 33 SDK와 Qt 6 SDK를 사용합니다. 작업 공간 루트에서 빌드합니다. 다른 SDK 경로는 `OBS_SDK`, `OBS_IMPORTS`, `QT_SDK` CMake 변수로 지정할 수 있습니다.

```powershell
cmake -S obs-image-source-converter/live -B obs-image-source-converter/obj/live33 -G "Visual Studio 17 2022" -A x64
cmake --build obs-image-source-converter/obj/live33 --config Release
```

비동기 이미지 플러그인은 아래 원본 커밋의 프로젝트에서 `utf8-live.patch`를 `git apply`로 적용하고 [Obs33ImageFile.cs](../obs33-plugin/Obs33ImageFile.cs)를 프로젝트 폴더에 둔 다음, .NET 10 SDK와 Visual Studio C++ 빌드 도구로 NativeAOT DLL을 만듭니다. [원본 커밋](https://github.com/YorVeX/xObsAsyncImageSource/tree/8ebb29a9c0fde27bddcbf5cdf9533cb1ae7be2d1)

```powershell
dotnet publish .\xObsAsyncImageSource.csproj -c Release -r win-x64 -o publish -p:DefineConstants=WINDOWS -p:NativeLib=Shared -p:SelfContained=true
```
