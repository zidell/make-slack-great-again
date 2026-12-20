# msga 로컬 작업 지침

## 수정 후 커밋·푸시·배포

- 기능 추가와 버그 수정을 포함한 모든 변경을 검증한 뒤 **별도 요청이나 재확인 없이 즉시 자기 작업만 커밋하고 `origin/master`에 푸시해 배포까지 완료한다.** 전역의 요청 시에만 푸시하는 규칙보다 이 저장소의 절차가 우선한다.
- 원격이 앞서 있으면 `git pull --rebase origin master` 후 다시 푸시한다. 강제 푸시는 하지 않는다.
- 원격에 커밋이 반영됐는지 확인한다. 앱 변경 시 아래 포크 릴리스 절차를 즉시 실행한다. Mac과 Windows에서 같은 원격 커밋을 빌드해 한 태그에 게시하고 GitHub Releases의 최신 버전에서 DMG·EXE와 각각의 매니페스트를 확인한다.
- 지침만 바꾼 경우에는 원격 반영을 확인하고 앱 릴리스는 생략한다. 배포에 실패하면 원인을 해결하고 다시 검증한다. 막힌 단계가 있으면 완료한 범위와 구분해 보고한다.

## 로컬 빌드와 포크 릴리스

- Windows에서는 `scripts/build.ps1`로 빌드하고 `build/msga.exe`를 실행한다. 실행 중인 앱을 정상 종료한 뒤 재빌드·재실행하고, 프로세스의 실행 경로를 확인한다.
- 업데이트는 원본(msga.app)이 아니라 포크의 GitHub Releases(`zidell/make-slack-great-again`, latest)를 따른다(`src/app/update/fork_release.h`). 버전은 `<원본 MSGA_VERSION>.<N>`(태그 `v39.2`, 업데이터가 비교하는 수는 `39*100+2`)이고, 원본 버전이 오르면 N은 1부터 다시 센다. 업데이트 확인은 릴리스 빌드(`MSGA_UPDATES=ON`)만 한다. 로컬 빌드(`build.sh`/`build.ps1`)는 `<버전>.0`이고 확인하지 않는다(설정에는 "Update checks not available."). 게시된 빌드가 로컬 수정본을 덮어쓰지 않게 하려는 것이다. 이미 공식 배포본으로 교체됐다면 앱을 정상 종료하고 해당 실행 파일만 제거한 뒤 재빌드해 강제로 다시 링크한다.
- 포크 릴리스: master를 push한 뒤 Mac에서 `scripts/fork-release.sh`를 실행하고, 같은 커밋을 받은 Windows에서 `scripts\fork-release.ps1`를 실행한다. 먼저 실행한 쪽이 태그와 릴리스를 만들고, 나중 쪽은 같은 릴리스에 자기 파일을 올린다. 올라가는 파일은 `msga-macos-arm64.dmg`/`.manifest`와 `msga-windows-x86_64.exe`/`.manifest`이고, 업데이터는 이 이름 그대로 받는다. Windows를 올리기 전까지는 Windows 사용자의 확인이 404로 조용히 실패한다. macOS DMG는 Developer ID로 서명만 하고 공증은 하지 않는다. 그래서 브라우저로 받은 첫 설치는 "그래도 열기"를 한 번 거쳐야 하지만, 앱이 직접 받은 업데이트에는 quarantine이 붙지 않는다.

- 이 체크아웃은 사용자가 실제로 쓰는 msga 빌드본이다. 소스를 수정하면 매번 끝에 재빌드하고 빌드본을 다시 실행한다.
  1. `./scripts/build.sh` (테스트를 고쳤거나 추가했으면 `--test`)
  2. 실행 중인 msga를 정상 종료: `osascript -e 'quit app id "com.nisdos.msga"'` (단일 인스턴스라 기존 프로세스가 있으면 새로 뜨지 않는다. `/Applications/msga.app`도 같은 번들 ID다)
  3. `open build/msga.app`으로 실행하고 `pgrep -fl 'build/msga.app'`으로 떠 있는지 확인한다
- `/Applications/msga.app`은 `build/msga.app`을 가리키는 심볼릭 링크다(Dock·Spotlight로 열어도 빌드본이 뜬다). 공식 DMG로 덮어쓰지 않는다.
- 이 Mac은 시스템 언어가 한국어라 `settings_tests`의 로캘 의존 검사 2건(AI 언어 "English", `dateLanguage() == "en"`)이 원본 코드에서도 실패한다. 이 2건 외의 실패만 회귀로 본다.
- macOS 서명: `credentials.cmake`(gitignored)의 `MSGA_CODESIGN_IDENTITY`에 Developer ID 인증서를 지정해 둔다. ad-hoc(`-`)으로 되돌리면 서명 요건이 빌드마다 바뀌는 cdhash가 되어 키체인이 빌드할 때마다 다시 묻는다.
- 원격: `origin` = 포크(`zidell/make-slack-great-again`), `upstream` = 원본(`punarinta/make-slack-great-again`). 작업은 `master`에 커밋해 `origin`에 push한다.
- 원본 업데이트 반영은 **우리 포크를 중심으로 선별 이식**한다. `git fetch upstream` 후 새 커밋과 실제 코드 경로를 읽고, 우리에게 없는 소규모 기능 개선이나 우리 코드에도 남아 있는 버그 수정만 `git cherry-pick` 등으로 가져온다. 원본의 버전이 높다는 이유로 전체 rebase하거나 우리 기능을 원본 방식으로 교체하지 않는다. 겹치는 기능·구조 개편·불필요한 변경은 제외하고, 가져올 것이 없으면 변경하지 않는다. 전체 upstream 재기반은 사용자가 별도로 명시했을 때만 한다. 선별한 수정은 관련 회귀 테스트와 `./scripts/build.sh --test`로 확인하고, 자기 변경을 커밋·push한 뒤 실제 실행본을 재실행한다. 번역 문자열이 바뀌었을 때만 `python3 src/tools/i18n.py update`로 테이블을 재생성한다.
- 원본 반영 충돌을 줄이는 구조(원본을 아예 안 건드릴 수는 없으니, 건드리는 면적을 줄인다):
  - 아직 푸시하지 않은 변경은 기능별로 묶는다. 이미 푸시한 기능은 후속 커밋으로 수정하고 공개 이력은 다시 쓰지 않는다.
  - **포크 기능은 원본 코드를 고쳐서 만들지 않고, 우리 쪽 파일에서 원본에 끼워 넣는(오버라이드) 방식으로 만든다.** 새 기능을 설계할 때 먼저 "원본을 몇 줄 건드리는가"를 기준으로 방식을 고른다.
    - 로직·데이터·UI는 새 파일(예: `screens/shell/channel_tint.*`, `sidebar_order_impl.h`)에 두고, 원본 파일에는 그 파일을 부르는 한두 줄(멤버 하나, 호출 하나, 테이블 항목 하나)만 남긴다. 새 파일은 원본 업데이트와 충돌하지 않는다.
    - 원본 동작을 바꿔야 하면 원본 함수 본문을 고치지 말고, 원본에 범용 훅(함수 포인터·콜백·빈 필드)을 하나 열고 동작은 우리 파일에서 채운다(예: 테마 토큰 덮어쓰기 `ui::setColorOverride`, 메뉴 항목 색 견본 `MenuItem::swatch`, 사이드바 이름 스타일 `Sidebar::styleName`).
    - 원본 함수의 결과를 바꿀 때는 그 함수 대신 바깥 호출 지점에서 덧붙인다(예: 채널 글자색 서브메뉴는 `Menus::chatItems`가 아니라 메뉴를 띄우는 `showChat`에서 `ChannelTints::withMenu`로 끼운다). 그러면 원본 함수와 원본 테스트가 그대로 남는다.
    - 원본 테스트는 고치지 않는다. 기존 항목의 순서·인덱스·키보드 경로가 바뀌지 않게 배치하고, 포크 기능의 테스트는 새 테스트 파일(`tests/.../test_<기능>.cpp`)에 둔다.
  - 원본 동작을 전제로 하는 기능(예: RTM 소켓 프레임을 이벤트로 쓰는 수신)은 테스트로 고정해, 원본이 전제를 바꾸면 rebase 직후 테스트가 깨지게 한다.
  - 레포 설정(클론마다 한 번): `git config rerere.enabled true; git config rerere.autoupdate true; git config merge.ours.driver true`. rerere는 한 번 푼 충돌을 다음 rebase에서 그대로 다시 적용하고, `merge.ours`는 `.gitattributes`가 지정한 번역 테이블(`languages_generated.cpp`)을 손으로 풀지 않고 원본 쪽으로 둔 뒤 재생성하게 한다. `.po`는 `merge=union`이라 양쪽 항목이 모두 남는다(`i18n.py update`가 msgid 기준으로 정리).
- 실행 중인 빌드본은 사용자의 실제 Slack 계정에 붙어 있다. System Events 등으로 키 입력을 보내는 테스트를 하지 않는다(Enter 한 번이 입력창 내용을 실제 채널에 전송한 적이 있다). 동작 확인은 단위 테스트와 사용자 직접 확인으로 한다.
- `claude_backend` 테스트는 전체 실행 중 가끔 단독으로 실패하고 재실행하면 통과한다(타이밍성). 재실행으로 통과하면 회귀로 보지 않는다.
- 진단 로그: `~/Library/Application Support/msga/MSGA/logs/msga-YYYY-MM-DD.log`(하루 한 파일, 14일 보관, 하루 32MB 상한). 메시지 누락·지연·연결 문제를 볼 때는 먼저 이 파일에서 다음을 찾는다.
  - `rtm:` 워크스페이스별 RTM 수명주기(연결 시도·streaming·socket closed·no pong·reconnecting in·wake probe)와 1시간 요약(스트리밍 비율, 끊김·재연결 수, 이벤트 종류별 개수)
  - `slack: … delivery` 실시간/폴링 전환 시점, `… never sent` / `… ahead of the stream` 안전망 폴링이 스트림 누락을 잡은 기록(채널 id, 몇 개, 몇 초 늦었는지)
  - `app: woke from sleep` / `network online|offline` 슬립·네트워크 이벤트
  - 이벤트 하나하나까지 보려면 `MSGA_LOG=debug`로 실행한다(`MSGA_LOG=debug build/msga.app/Contents/MacOS/msga`).

- Linux는 X11과 Wayland를 함께 지원한다. MSGA 글자 크기 하한은 9px이며 설정 화면·키보드 확대/축소·저장값에 같은 범위를 적용한다. 기본 Chrome 로그인은 평소 프로필의 일반 탭을 열고 그 프로필의 Slack 세션만 읽는다. 원격 디버깅·시크릿/게스트/임시 프로필로 바꾸지 않고, 완료·취소·앱 종료 시 사용자의 Chrome을 닫거나 지우지 않는다. 활성 Chrome의 WAL 데이터는 시스템 SQLite의 읽기 전용 스냅샷으로 읽는다. 개인 브라우저/Slack 계정으로 자동 입력 시험하지 않으며 가짜 프로필·브라우저로 수명주기를 검사한다.
