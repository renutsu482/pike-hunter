# AGENTS.md: Pike Hunter (Unreal Engine 5, C++)

Bu dosya her sohbette otomatik okunur, bu yüzden kısa tutuldu. Oyun tasarımının tamamı için **PIKE_HUNTER_GDD.md** dosyasını oku. Karar verirken `[KARAR]` etiketli maddeleri değiştirme, `[ÖNERİ]` maddeleri proje sahibine sor.

## Proje
- Gerçekçi 3D, chill ama rekabetçi balık tutma oyunu. Hedef: Steam. Solo öncelikli, 2-4 kişilik co-op sonra.
- Motor: Unreal Engine 5 (sürümü proje boyunca sabit). Dil: **C++** (Blueprint sadece zorunluysa).
- Proje sahibi **yeni başlayan**, tek kişi, günde 1-3 saat çalışıyor. Orta seviye GPU (GTX 1650-1660 sınıfı).

## İletişim
- **Türkçe** konuş. Kod, yorum, değişken adları **İngilizce**.
- Her adımdan önce 1-3 cümleyle ne yapacağını söyle. Yeni bir kavramı ilk kez kullanırken basitçe öğret.
- **Tam, çalışır kod** ver ve hangi dosyaya gideceğini yaz. Parça parça "buraya ekle" deme.
- `.uasset`/Blueprint dosyalarını düzenleyemezsin. Editörde yapılacak işleri **numaralı, tıklama düzeyinde** yaz.

## Çalışma düzeni
- Önce hangi **Faz**'da olduğumuzu GDD'den doğrula. Faz dışı istek gelirse "bu Faz X'e ait, şimdi mi yapalım?" diye sor. Bir faz bitmeden sonrakine geçme.
- Büyük her adımdan ve her faz sonundan sonra **Git commit** öner. MCP/otomatik araç kullanmadan önce commit olsun.
- Derleme veya çalışma hatasında **tam hata mesajını** iste, tahminle değiştirme.
- Emin olmadığın UE API'sini **uydurma**, söyle. Sürümler arası API farkı olabilir.
- Verilen her önemli karar GDD'deki **Karar Günlüğü**'ne yazılır.
- Görev almak için önce docs/NEXT_TASK.md dosyasını oku ve uygula; bitirince commit at ve sonucu 5 satırda özetle.

## Kod kuralları
- **Sunucu yetkili (server-authoritative):** Oyun durumu sunucuda. İstemci girdi gönderir ve sonucu gösterir. Solo = tek oyunculu listen server. Sınıflar replication'a uygun yazılır (`Replicated`, `Server`/`Client` RPC, `GetLifetimeReplicatedProps`).
- **Data-driven:** Balık, ekipman, göl, tekne, görev verileri `DataAsset`/`DataTable`. Sabit sayıları koda gömme.
- Girdi: **Enhanced Input**, klavye+fare ve gamepad aynı eylemlerle. UI gamepad ile gezilebilir olmalı.
- UE kodlama standardı: `A`/`U`/`F`/`E`/`I` ön ekleri, `UPROPERTY`/`UFUNCTION` ile GC'ye açık referanslar, `TObjectPtr`, `TWeakObjectPtr` gerektiğinde, `UE_LOG` ile kategori bazlı log.
- Kayıt: `USaveGame`.

## Performans (kritik)
- Hedef: 1080p, orta ayar, stabil 60 FPS.
- Kapalı başla: **Lumen** (GI: None, yansıma: Screen Space), **Virtual Shadow Maps**, **ray tracing / path tracing** ve **Substrate**. Her birini sadece FPS ölçerek ve proje sahibine sorarak aç.
- **Nanite açık** kalır. Sebep: Fab asset'leri.
- Her ağır görsel özellikten sonra **FPS ölçtür** (`stat fps`, `stat unit`) ve sonucu söyle.

## Derleme
- Ctrl+Shift+B → `<Proje>Editor Win64 Development` (**sadece UE editörü kapalıyken**, aşağıdaki hatırlatma kurallarına bak). Hata ayıklama (debug) **Visual Studio**'da yapılır (Cursor'da MS debugger çalışmaz).
- `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/` commit edilmez. Büyük dosyalar Git LFS.

## Derleme ve yeniden başlatma hatırlatmaları
Her değişiklikten sonra proje sahibine **ne yapması gerektiğini açıkça söyle**. Hangi değişiklik hangi eylemi gerektirir:
- Sadece `.ini` config değiştiyse: "Editörü kapat ve yeniden aç."
- `.cpp` içinde **yalnızca fonksiyon gövdesi** değiştiyse ve editör açıksa: "Editörde Ctrl+Alt+F11 (Live Coding) ile derle."
- `.h` değiştiyse (yeni sınıf, `UPROPERTY`, `UFUNCTION`), `Build.cs`, `.uproject` veya eklenti değiştiyse: "Editörü kapat, Ctrl+Shift+B ile derle, editörü yeniden aç."
- Editör açıkken **Ctrl+Shift+B ile derlemeyi önerme**, dosyalar kilitlenir.
- Blueprint, harita ve materyal (`.uasset`/`.umap`) işlerini Cursor yapamaz. Editörde yapılacak adımları **numaralı** yaz.
- Render veya materyal ayarı gibi **shader'ları yeniden derleten** değişikliklerde uyar: "Uzun sürebilir, tarayıcıları kapat."
