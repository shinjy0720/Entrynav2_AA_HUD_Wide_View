# EntryNav2 Android Auto HUD Wide View (MINI 커스텀)

BMW/MINI **EntryNav2**(EntryEVO, 리눅스)에서 Android Auto 길안내를 윈드실드 HUD 로 보내는 빌드의 릴리스(`aahud-<sha>`)를 모아 두는 레포입니다.
설치는 **MINI Custom App Installer** 앱의 'EntryNav2 Android Auto HUD' 탭이 이 레포의 릴리스를 받아서 합니다.

## 구조

`entry-aad(+ aa-hud-shim.so) → /tmp/carplay_rgd.sock(iAP2 길안내) → HUD 렌더러 → 윈드실드 HUD`

- `tools/aahud/src/aa_hud_shim.c`: entry-aad 에 LD_PRELOAD 하는 자작 shim
- `tools/aahud/wrapper/entry-aad`: /opt/aa/entry-aad 자리에 들어가는 래퍼(원본은 entry-aad.orig)
- `tools/aahud/build-aahud.sh`: zig 로 ARM 크로스컴파일(cerary hud_bridge 렌더러도 함께, 자체완결 설치용)

## 만드는 법

Actions → **Build Android Auto HUD (EntryNav2)**.

## 관련 레포

- Android Auto 한글판(en2aa-): [shinjy0720/Entrynav2_Android_auto](https://github.com/shinjy0720/Entrynav2_Android_auto)
- CarPlay HUD Wide View: [shinjy0720/Entrynav2_Carplay_Hud_Wide_View](https://github.com/shinjy0720/Entrynav2_Carplay_Hud_Wide_View)

## 라이선스

- `tools/aahud` 는 MINI 커스텀 자작.
- cerary 렌더러(hud_bridge): PolyForm Noncommercial. OEM libvmost* 는 재배포하지 않습니다.
- entry-aad(Jiraiya43): PolyForm Noncommercial 1.0.0 — 이 레포는 entry-aad 를 담지 않습니다.
