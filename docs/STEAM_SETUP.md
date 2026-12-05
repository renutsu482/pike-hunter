# Steam yayını — Recep'in yapacakları ve sonra bizim yapacaklarımız

Şu an oyun `OnlineSubsystemNull` ile çalışıyor (LAN/IP ile çok oyunculu). Steam'e çıkmak için aşağıdaki adımlar gerekiyor. **1–3 elle (hesap/ödeme/kimlik gerektirir), 4+ benim/Cursor'un işi.**

## Recep'in elle yapacakları
1. **Steamworks hesabı**: https://partner.steamgames.com → Steamworks Partner'a kayıt ol (vergi/banka/kimlik formları, ~100 USD uygulama ücreti "Steam Direct"). Bunu ben yapamam.
2. **Uygulama (App) oluştur** → bir **AppID** al (sayı). Bana sadece bu sayıyı yaz.
3. Mağaza sayfası için içerik (ben taslak yazarım): kısa açıklama, uzun açıklama, 5+ ekran görüntüsü, kapsül görselleri (header 460x215, capsule 231x87 / 467x181 / 616x353, library 600x900), fragman.

## AppID geldikten sonra (Claude/Cursor)
4. `DefaultEngine.ini`: `[OnlineSubsystem] DefaultPlatformService=Steam`, `[OnlineSubsystemSteam] SteamDevAppId=<AppID>`, `bEnabled=true`; `.uproject` içinde `OnlineSubsystemSteam` eklentisi; `steam_appid.txt` (Binaries yanına, sadece geliştirme).
5. `PikeSessionSubsystem` Steam oturumlarını (`FOnlineSessionSettings` + `bUsesPresence`, lobiler) kullanacak şekilde test edilir; Null yedek (LAN) kalır.
6. Başarımlar (achievements) ve bulut kaydı: oyuncu profili/kayıt `SaveGame` → Steam Cloud (isteğe bağlı).
7. Steam girdi/ekran görüntüsü, overlay uyumluluğu; "Steam Deck Verified" için gamepad/yazı boyu kontrolü (UI minFont 16.5 zaten OK).
8. Paketleme: `Tools/` içine `package_game.ps1` (Win64 Shipping, cook, pak) + `SteamPipe` depot betiği (`app_build.vdf`, `depot_build.vdf`) yazarım.
9. Yaş/ESRB, fiyat, çıkış tarihi, **en az 2 hafta önce "Coming Soon" sayfası** (Steam kuralı) — Recep karar verir.

## Notlar
- Test AppID olarak **480 (Spacewar)** geliştirme sırasında kullanılabilir; yayında kendi AppID'miz olmalı.
- Steam SDK'sı motorla birlikte gelir (`Engine/Source/ThirdParty/Steamworks`), ayrıca indirme gerekmez; ama Steam istemcisi açık olmalı.
