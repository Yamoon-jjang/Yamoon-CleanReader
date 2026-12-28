# 야문 클린리더 — 작업 안내 (Claude용)

흐트러진 txt·EPUB의 문단을 정리하고 읽기 모드로 보여 주는 Windows 프로그램입니다.
정리 엔진은 `src/engine.cpp`(플랫폼 독립), 화면은 `src/main.cpp`(Win32)입니다.
찾기·바꾸기 창은 `src/search_replace.inc`, 조사 맞춤·목차 회차 번호 확인·바뀐 곳 표시의 계산은 `src/reader_tools.h`(헤더만, 플랫폼 독립)입니다.
소리 내어 읽기(AI 음성)는 `src/tts.inc`(내려받기·재생·화면 연동, 음성은 이 exe를 `--tts-worker`로 다시 켠 별도 프로세스가 만듦), 읽는 규칙은 `src/tts_text.h`, 태그 줄 판별은 `src/tag_line.h`(정리 엔진과 함께 씀), 압축 풀기는 `src/tts_pack.h`, mp3 저장은 `src/tts_save.inc`(화면 · mp3 변환)와 `src/tts_parts.h`(회차별 나누기)입니다. 정리 엔진은 음성을 모릅니다. 읽는 규칙을 고치면 `tests/check_tts_text.py`에, 감정 낭독(`tts_text.h`의 `Feel`)과 대사 나누기를 고치면 `tests/check_tts_feel.py`에 사례를 더하고, 내려받는 주소를 바꾸면 크기·SHA-256과 `kTtsPack` 이름을 함께 바꿉니다.
사용자는 자기 PC에서 빌드하지 않습니다. 빌드·릴리스는 GitHub Actions(`.github/workflows/build.yml`)가 합니다.

## "이 글이 이렇게 정리된다"는 신고를 받으면

1. 받은 원문을 UTF-8 파일로 만들어 문제를 재현합니다.
   `python3 tests/run_cases.py`가 쓰는 `tests/tidy_cli.cpp`를 엔진과 함께 빌드해 쓰면 됩니다(기본 옵션).
2. 엔진을 고칩니다. 특정 글자 하나만 피하지 말고 같은 종류의 경우 전체를 다룹니다.
   애매하면 원문 줄을 그대로 두는 쪽이 안전합니다(잘못 합친 줄이 덜 정리된 줄보다 나쁨).
3. 그 글을 새 사례로 추가합니다: `tests/cases/<영문_사례이름>/input.txt`
   - 문제 부분만 **짧게** 잘라 넣습니다(공개 저장소). 소설 원문을 길게 넣지 말고, 필요하면 같은 모양의 문장으로 바꿉니다. 성인 묘사는 넣지 않습니다.
   - **보이지 않는 제로폭 글자(U+200B, U+200C, U+200D, U+2060, U+FEFF 등)는 반드시 지우고** 넣습니다.
     (사용자가 보낸 원문에서 그대로 옮기지 않음. 제로폭 처리 자체를 시험할 때는 직접 만든 짧은 글로 함)
   - `python3 tests/run_cases.py --new <사례이름>`으로 `expected.txt`를 만들고, 결과가 맞는지 눈으로 확인합니다.
4. `python3 tests/run_cases.py`로 **모든 사례**를 돌립니다. 의도하지 않은 사례가 바뀌면 고친 방법을 다시 생각합니다.
   이 도구는 공백을 뺀 글자가 원문과 결과에서 같은지도 확인합니다.
5. 나머지 검사도 통과해야 합니다.
   `python3 tests/verify_source_contracts.py` (엔진을 바꾸면 이 파일의 엔진 해시·버전 확인을 함께 고침),
   `python3 tests/compare_search_242_243.py`, `python3 tests/check_toc_lines.py`, `python3 tests/check_toc_insert.py`, `python3 tests/check_reader_tools.py`, `python3 tests/check_edit_source.py`, `python3 tests/check_long_line.py`, `python3 tests/check_tts_text.py`
   (`reader_tools.h`를 고치면 `check_reader_tools.py`에 사례를 더합니다)
6. 옵션을 켠 상태에서만 생기는 문제(예: "쪽 번호·광고·HTML 제거")는 사례 폴더에 `options.txt`(예: `--junk`)를 두면
   그 옵션으로 정리해 비교합니다. 이런 사례는 글자 수 확인을 하지 않습니다(줄을 지우는 옵션).
   쓸 수 있는 옵션: `--junk` `--chapnorm`(제목 번호 통일) `--mark1`/`--mark2`(제목 위아래 점선 / 【 】) `--quote1`~`--quote4`(둥근 / 곧은 / 낫표 / 꺾쇠 따옴표) `--parasep1`(문단 사이 줄바꿈만)
   `--scene1`(장면 전환 표시 넣기) `--scenemark=~~~`(장면 전환 표시, 고급 설정) `--rulelen=8`(제목 점선 칸 수, 고급 설정)

## 지켜야 할 것

- 주 대상은 한국어 소설입니다. 한국어 정리에 어떤 문제도 생기면 안 됩니다.
- 문서 전체에서 제로폭 글자를 절대 지우지 않습니다(정리 결과에 그대로 남김).
- 읽기 모드 속도가 느려지는 수정은 하지 않습니다.
- 화면 색은 `main.cpp`의 `kSkins` 세 벌(청회색·미색·어두운 색)에서만 정합니다. 색은 옵션 상자 다섯 개의 머리(앞 아이콘 색을 옅게)와 두 글 칸 머리에만 쓰고, 제목 표시줄은 모든 창이 `bar` 한 색이며 야문 Novel Translator와 같은 값을 씁니다. 누르는 단추의 아이콘은 한 가지 색으로 둡니다(산만해 보이지 않게). 읽기 도구 아이콘만 한 군데를 `Tint` 색으로 옅게 넣습니다(테마를 따라감, 켜진 단추는 강조색 하나).
- 화면에 없는 설정은 고급 설정 파일(`YamoonCleanReader_고급설정.ini`, main.cpp의 "고급 설정 시작/끝" 구간)에 둡니다. 항목을 더하면 기본값일 때 동작이 그대로인지 확인하고, 파일 안 설명·매뉴얼 5장 [고급 설정]·`tests/check_advanced_windows.py`(Windows CI에서 실행)를 함께 고칩니다.
- 배포 zip에는 exe·README.txt·THIRD_PARTY_NOTICES.txt·LICENSE.txt·samples만 들어갑니다. `tests/`와 이 파일은 들어가지 않습니다.
- 매뉴얼(`dist/README.txt`, CRLF 줄바꿈 유지)과 릴리스 설명에 개발 과정을 쓰지 않고, 배포본 기준으로 씁니다.
- 저장소 `README.md`에는 버전별 변경 내용을 쓰지 않습니다(변경 내용은 릴리스 설명에만). 기능 소개가 바뀔 때만 고치고, 한국어 본문을 고치면 아래 English 부분도 맞춥니다.

## 버전을 올려 배포할 때

`src/main.cpp`의 `kVersion`·`kDate`, `src/app.rc`의 버전 4곳, `dist/README.txt` 머리말과 맨 끝 버전 기록,
`tests/verify_source_contracts.py`의 버전 확인,
`.github/release-notes/v<버전>.md`(이 파일이 있어야 main에 올렸을 때 릴리스가 만들어짐)를 함께 고칩니다.
커밋은 GitHub API로 만들어 "Verified"로 표시되게 합니다(로컬 git push로 올린 커밋은 Unverified로 보임).
