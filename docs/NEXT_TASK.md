# Görev 15.7: Mod 52 güncelle + menü yerelleştirme boşlukları

Küçük görev, tek commit.

## 1) Mod 52 (WALK) `WALK FAIL rock N: ISM does not block Pawn`
15.4'te kaya ISM'lerinin pawn engeli **bilerek kapatıldı** (engel artık kaya boyutunda basık küre proxy'ler). Test eski varsayımı kontrol ediyor. Güncelle:
- Her kaya örneği için, kaya merkezine yakın bir noktada pawn kanalı `ECC_Pawn` ile **proxy (veya kaya) engelliyor mu** kontrol et (ör. kaya merkezinden dışarı doğru bir kapsül sweep veya `ProxyActors` sayacı > 0 ve proxy BlockAll pawn). ISM'in kendisinin pawn'ı engellemesini şart koşma.
- "rocks globalMinDist" satırı FLT_MAX basıyor: ölçüm gerçekten yapılsın (proxy'lere veya kayalara en yakın mesafe), yoksa kaya sayısı 0 ise açıkça "no rocks" yaz.
- Mod 52 üç gölde yeşil. Aynı anda mod 74 üç gölde yeşil kalmalı.

## 2) Menü yerelleştirme boşlukları (TR modunda İngilizce kalanlar)
Ekran görüntüsü `PikeHunter/Saved/StageShots/m03_settings.png` (pike.lang tr): sekmelerde **"Language"**, **"Controls"**, alt düğmede **"Apply / Save"** çevrilmemiş. Taramayı genişlet: `Menu/MainMenuWidget.cpp`, `Equipment/InventoryComponent.cpp` ve ilgili widget'larda `FText`/`LOCTEXT`/ham `TEXT("...")` kullanıcıya görünen tüm sabit metinleri bul, hepsini yerelleştirme tablosuna (`PikeLanguageSettings.cpp` / `Content/Localization` / mevcut sistem neyse) ekle, TR ve EN karşılıklarıyla. Mod 69 yerelleştirme testi bu yeni anahtarları da kapsasın (TR modunda bilinen İngilizce kalıntı yok).
- Ayarlar paneli genişliği: m03'te ~%51; hedef >=%55 (1600x900'de >=880 px). Alt "Geri / Kaydet" çubuğu aynı kalsın.

## 3) Regresyon
Mod 3 (Landed ~59.3–59.5 s), 51–60, 61–75 (64 `CALMAUDIO OK`). `pike.shots 2` (TR) ve EN için m01, m03 çekimlerini yenile (`StageShots/lang/`).

## Dokunulacak dosyalar
`Fishing/FishingComponent.cpp` (test 52, 69), `Menu/MainMenuWidget.cpp`, `Equipment/InventoryComponent.cpp`, yerelleştirme dosyaları. Python/asset dosyalarına DOKUNMA.

## Kabul kriteri
- Mod 52 yeşil, mod 74 yeşil.
- TR modunda m03 çekiminde İngilizce etiket yok; mod 69 yeşil.
- Testler `GameUserSettings.ini` Pike bölümlerini iş bitince sil.

## Commit mesajı
`fix(tests,ui): walk test matches rock pawn proxies, localize remaining menu strings, wider settings (step 15.7)`

Bitince `docs/NEXT_TASK.md`'yi "Görev yok" yap, `STATUS.md`'ye 15.7 yaz.
