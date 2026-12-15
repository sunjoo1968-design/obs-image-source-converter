# OBS 이미지 소스 변환기

**OBS 33에서 실행 중에 변환하려면 [OBS 도구 메뉴용 이미지 소스 일괄 관리 v2.0.0](live/README.md)을 사용하세요.**

**제작자 SunjooAn · v1.0.0 · Windows x64**

OBS에 이미지를 평소처럼 드래그해 추가한 뒤, 장면 모음에 저장된 일반 이미지 소스를 한꺼번에 `Image (Async)`로 바꿀 수 있습니다. 한 소스만 선택하거나 여러 소스를 골라 바꿀 수도 있고, 비동기 이미지를 일반 이미지로 되돌릴 수도 있습니다.

## 사용 방법

1. OBS 33에서 비동기로 변환하려면 ZIP에 포함된 **xObsAsyncImageSource 한글 경로 수정판 v1.2.1**을 설치하세요. 설치 경로는 `OBS33-UTF8-Plugin/설치 안내.md`에 있습니다. OBS의 소스 추가 메뉴에서 **Image (Async)** 를 확인하세요. 다른 OBS 버전은 해당 버전과 호환되는 원본 플러그인을 사용하세요. 일반 이미지로 되돌리는 기능은 플러그인 없이 쓸 수 있습니다. [YorVeX의 공식 릴리스](https://github.com/YorVeX/xObsAsyncImageSource/releases)
2. OBS에 이미지를 추가한 뒤 **OBS를 완전히 종료**해 장면 모음을 저장하세요.
3. 배포 ZIP을 풀고 `ObsImageSourceConverter.exe`를 실행하세요. 설치나 별도 .NET 런타임이 필요 없는 Windows x64용 실행 파일입니다.
4. **장면 모음**에서 대상을 선택하세요. 기본 위치는 `%APPDATA%\obs-studio\basic\scenes`입니다. 포터블 OBS나 내보낸 장면 모음은 **JSON 열기…**로 해당 파일을 선택하세요.
5. 버튼을 눌러 바로 저장하세요.

   | 할 일 | 버튼 |
   | --- | --- |
   | 장면 모음의 모든 일반 이미지를 비동기로 변환 | **전체 → 비동기** |
   | 선택한 일반 이미지만 비동기로 변환 | **선택 → 비동기** |
   | 장면 모음의 모든 비동기 이미지를 일반으로 되돌리기 | **전체 → 일반** |
   | 선택한 비동기 이미지만 일반으로 되돌리기 | **선택 → 일반** |
   | 장면 모음 전체를 특정 시점으로 되돌리기 | **백업 복원…** |

6. OBS를 다시 열어 변환된 소스를 확인하세요. 내보낸 JSON을 편집한 경우에는 OBS의 **장면 모음 → 가져오기**로 적용하세요.

목록의 한 행은 이미지 소스 하나입니다. `Ctrl` 또는 `Shift`로 여러 행을 선택할 수 있습니다. 같은 소스를 여러 장면에서 참조하면 해당 장면에 모두 반영됩니다. 변환 범위는 선택한 장면 모음의 이미지 소스 전체입니다. OBS가 종료되고 버튼을 눌렀을 때 변환하며, 이후 새로 드래그한 이미지도 같은 방법으로 바꿀 수 있습니다.

## 백업과 원복

변환기는 OBS가 저장한 JSON에서 대상 소스의 `id`와 해당하는 `versioned_id` 값만 바꿉니다. 이미지 파일 경로, 이름, UUID, 필터, 장면 배치와 자르기 설정은 원래 데이터 그대로 유지됩니다.

변환할 때마다 원본 JSON은 선택한 파일 옆의 `OBS 이미지 변환기 백업\<장면 모음 파일명.json>\` 아래에 날짜와 시각을 포함한 이름으로 저장됩니다. **백업 복원…**을 누르면 백업을 골라 파일 전체를 복원할 수 있습니다. 복원 직전 상태도 별도로 저장됩니다. 변환 이후에 OBS에서 추가한 변경은 살리고 소스 종류만 되돌리려면 **선택 → 일반** 또는 **전체 → 일반**을 사용하세요.

## 소스에서 빌드

.NET 8 SDK가 있는 Windows에서 프로젝트 폴더를 열고 실행하세요.

```powershell
dotnet run --project .\tests\Converter.Tests.csproj -c Release
dotnet publish .\ObsImageSourceConverter.csproj -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:EnableCompressionInSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:DebugType=none
```

배포 ZIP의 OBS 33용 플러그인은 YorVeX의 MIT 라이선스 소스를 바탕으로 만들었습니다. SunjooAn 수정판은 플러그인이 한글 등 UTF-8 경로를 온전히 복사하도록 수정했으며, 기존 소스 유형 ID인 `xObsAsyncImageSource`를 사용합니다. [원본 프로젝트 및 라이선스](https://github.com/YorVeX/xObsAsyncImageSource)
