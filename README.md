# EntryNav2 AA HUD — Android Auto HUD Wide View (MINI 커스텀)

BMW/MINI **EntryNav2**(EntryEVO, 리눅스)에서 **Android Auto 길안내를 우리 Wide View 그림으로 HUD 에** 띄웁니다. 시험 단계.
설치는 **MINI Custom App Installer** 앱의 'EntryNav2 AA HUD' 탭이 이 레포의 릴리스(`en2aawv-V<버전>`)를 받아서 합니다.

## 구조 (V1.0.1~: 단독 설치, CarPlay HUD 와 따로)

```
휴대폰 ─(Android Auto)→ entry-aad (Jiraiya43, 수정 없음)
                          └ aa-hud-shim.so (LD_PRELOAD): 복호화된 길안내 메시지를 읽기만 함
                               0x8003 상태 · 0x8006 길안내(방향·도로·차선·다음 방향) · 0x8007 위치(거리·남은 거리·도착시간·현재 도로)
                               → iAP2 길안내(0x5201/0x5202/0x5204) → /tmp/aahud/carplay_rgd.sock
                                    → mini_hud_aa (AA 전용 렌더러, 서비스 en2-aa-hud) → HUD
iDrive 커넥티드 › 'AA HUD 고급설정' (En2AaHudMenu) → /var/local/data/aahud 설정 파일
```

| | CarPlay HUD (Entrynav2_Carplay_Hud_Wide_View) | AA HUD (이 레포) |
|---|---|---|
| 렌더러 | /opt/hud-port/mini_hud (hud-bridge.service) | /opt/aa-hud/mini_hud_aa (en2-aa-hud.service) |
| 설정 | /var/local/data/minihud | /var/local/data/aahud |
| RAM 파일·소켓 | /tmp/minihud*, /tmp/carplay_rgd.sock | /tmp/aahud/ |
| iDrive 메뉴 | 'CP HUD 고급설정' MiniHudMenu (Etch 207) | 'AA HUD 고급설정' En2AaHudMenu (Etch 208, 이미지 57101) |

- 렌더러는 같은 빌드(MINI 패치 체인 + Wide View)를 AA 경로로 만든 것 — 그림이 카플레이와 같습니다. 둘 다 경로가 있을 때만 HUD 를 잡고
  (경로 없을 때 화면은 시험 스위치 hud_en2_idle 때만), 카플레이와 Android Auto 는 동시에 연결되지 않으므로 번갈아 씁니다.
- 원작자 계기판·HUD 출력(kombi)은 쓰지 않습니다(한글판 en2aa 는 그것을 꺼 둡니다).
- 끄기: `/var/local/data/AA/aa-hud-off` (래퍼가 shim 없이 시작) 또는 메뉴의 'Android Auto 길안내 HUD에 표시', 완전 제거: 앱의 '복구'.

| 경로 | 내용 |
|---|---|
| `aa/en2_aawv_shim.c` | shim (SSL_read / SSL_free 후킹, 결과는 그대로) |
| `aa/aa_nav.h`, `aa/aa_to_rg.h` | AA 길안내 해석 · AA→iAP2 방향 대응 (AA_HUD_Wide_View 에서 복사, MINI 커스텀) |
| `build/build-aawv.sh` | shim · mini_hud_aa · 메뉴 · 서비스 · 카메라 DB 를 payload 로 |
| `build/make_aa_menu.py` | EntryNav2 Wide View 메뉴를 AA 메뉴(이름·커넥터·이미지·제목·설정 폴더)로 |
| `systemd/en2-aa-hud.service`, `wrapper/entry-aad` | 서비스, /opt/aa/entry-aad 래퍼 (원본은 entry-aad.orig) |
| `tests/` | 끝까지 시험: 가짜 vmostd·HUD 위의 렌더러에 AA 메시지를 넣어 기록·그림·경로 끝 확인 |

## 만드는 법

Actions → **Build EntryNav2 Android Auto HUD Wide View** (버전은 `VERSION` 파일). 호스트 시험을 통과해야 릴리스됩니다.

## 버전

| 버전 | 바뀐 것 |
|---|---|
| V1.0.1 | 단독 설치: AA 전용 렌더러·서비스·메뉴 'AA HUD 고급설정'(커넥티드), CarPlay HUD 와 겹치지 않음 |
| V1.0.0 | Wide View 기반으로 새로 만듦: 휴대폰 길안내를 직접 읽어 EntryNav2 Wide View 로 (예전 aahud- 의 0xB006 캡처 + cerary 렌더러 방식은 끝) |

예전 `aahud-` 릴리스 3개는 기록으로 남겨 둡니다(앱은 더 이상 쓰지 않음).

## 라이선스

- `aa/`, `wrapper/`, `build/`, `tests/` 는 MINI 커스텀 자작.
- entry-aad(Jiraiya43): PolyForm Noncommercial 1.0.0 — 이 레포는 entry-aad 를 담지 않습니다.
