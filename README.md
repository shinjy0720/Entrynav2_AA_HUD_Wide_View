# EntryNav2 Android Auto HUD Wide View (MINI 커스텀)

BMW/MINI **EntryNav2**(EntryEVO, 리눅스)에서 **Android Auto 길안내를 우리 Wide View 그림으로 HUD 에** 띄웁니다. 시험 단계.
설치는 **MINI Custom App Installer** 앱의 'EntryNav2 AA HUD' 탭이 이 레포의 릴리스(`en2aawv-V<버전>`)를 받아서 합니다.

## 구조

```
휴대폰 ─(Android Auto)→ entry-aad (Jiraiya43, 수정 없음)
                          └ aa-hud-shim.so (LD_PRELOAD, 이 레포): 복호화된 길안내 메시지를 읽기만 함
                               0x8003 상태 · 0x8006 길안내(방향·도로·차선·다음 방향) · 0x8007 위치(거리·남은 거리·도착시간·현재 도로)
                               → iAP2 길안내(0x5201/0x5202/0x5204) 로 바꿔 /tmp/carplay_rgd.sock
                                    → EntryNav2 Wide View 렌더러(mini_hud) — 카플레이와 같은 디코더·같은 그림 → HUD
```

- 그리기는 **EntryNav2 Wide View**(`Entrynav2_Carplay_Hud_Wide_View`)가 합니다. 앱의 'EntryNav2 AA HUD' 설치가 Wide View 가 없으면 그 최신 판을 먼저 깔아 주므로, 카플레이 HUD 를 따로 설치할 필요가 없습니다.
- 원작자 계기판·HUD 출력(kombi)은 쓰지 않습니다(한글판 en2aa 는 그것을 꺼 둡니다).
- 끄기: `/var/local/data/AA/aa-hud-off` (래퍼가 shim 없이 시작), 완전 제거: 앱의 '복구'.

| 경로 | 내용 |
|---|---|
| `aa/en2_aawv_shim.c` | shim (SSL_read / SSL_free 후킹, 결과는 그대로) |
| `aa/aa_nav.h`, `aa/aa_to_rg.h` | AA 길안내 해석 · AA→iAP2 방향 대응 (AA_HUD_Wide_View 에서 복사, MINI 커스텀) |
| `wrapper/entry-aad` | /opt/aa/entry-aad 자리에 들어가는 래퍼 (원본은 entry-aad.orig) |
| `build/build-aawv.sh` | ARM(glibc 2.15) 빌드 |
| `tests/` | 끝까지 시험: 가짜 vmostd·HUD 위의 Wide View 렌더러에 AA 메시지를 넣어 기록·그림·경로 끝 확인 |

## 만드는 법

Actions → **Build EntryNav2 Android Auto HUD Wide View** (버전은 `VERSION` 파일). 호스트 시험을 통과해야 릴리스됩니다.

## 버전

| 버전 | 바뀐 것 |
|---|---|
| V1.0.0 | Wide View 기반으로 새로 만듦: 휴대폰 길안내를 직접 읽어 EntryNav2 Wide View 로 (예전 aahud- 의 0xB006 캡처 + cerary 렌더러 방식은 끝) |

예전 `aahud-` 릴리스 3개는 기록으로 남겨 둡니다(앱은 더 이상 쓰지 않음).

## 라이선스

- `aa/`, `wrapper/`, `build/`, `tests/` 는 MINI 커스텀 자작.
- entry-aad(Jiraiya43): PolyForm Noncommercial 1.0.0 — 이 레포는 entry-aad 를 담지 않습니다.
