# Pike Hunter: Oyun Tasarım Belgesi ve Cursor Başlangıç Kılavuzu

> **Cursor / AI asistan için:** Bu dosyayı projenin ana klasörüne koy ve her yeni oturumda önce oku.
> `[KARAR]` ile işaretli maddeler proje sahibinin kesin kararlarıdır, değiştirme.
> `[ÖNERİ]` ile işaretli maddeler varsayılan tekliflerdir. Uygulamadan önce proje sahibine sor ya da onayla.
> Proje sahibi **yeni başlayan** biridir. Çalışma kuralları en altta ("Cursor Çalışma Kuralları").

---

## 1. Vizyon

**Pike Hunter**, İskandinav/Avrupa göllerinde geçen, gerçekçi 3D, **chill ama rekabetçi** bir bilgisayar balık tutma oyunudur. Oyunun yıldızı **turna (pike)** balığıdır.

Üç temel direk:
1. **Chill:** Rahat atmosfer, güzel göl, güzel ses, baskı yok.
2. **Derinlik:** Simülasyon tarzı balık mücadelesi (olta eğilmesi, drag, misina dayanımı), ekipman çeşitliliği.
3. **Döngü ve rekabet:** Tut → sat/bırak/trofe → geliştir → daha büyük balık. Liderlik tablosu, turnuva, haftalık etkinlik.

Oyuncu **solo oynayabilir (öncelik solo)**, isterse 2-4 kişilik arkadaş odasıyla birlikte oynar.

---

## 2. Kesinleşen Kararlar

| Konu | Karar |
|---|---|
| Platform | `[KARAR]` PC (Windows varsayılır) |
| Hedef | `[KARAR]` Steam'de satış |
| Motor | `[KARAR]` Unreal Engine 5 |
| Görünüm | `[KARAR]` 3D, tamamen gerçekçi |
| Kamera | `[KARAR]` Birinci şahıs (FPS) |
| Mod | `[KARAR]` Solo öncelikli + 2-4 kişilik arkadaş odası (co-op) |
| Kontrol | `[KARAR]` Klavye+fare ve **gamepad desteği** |
| Mekanik | `[KARAR]` Simülasyon tarzı mücadele (olta eğilmesi, drag, misina dayanımı) |
| Zorluk | `[ÖNERİ]` "Rahat" ve "Gerçekçi" modu (rahat modda drag/gerilim yardımı var). Çünkü hem chill hem simülasyon istiyoruz. |
| Tema | `[KARAR]` Avrupa / İskandinav |
| Başlangıç | `[KARAR]` 3 farklı mera/göl |
| Balıkçılık türü | `[KARAR]` Kıyıdan ve tekneden |
| Tekneler | `[KARAR]` Kademeli: kürek, motorlu, büyük tekne |
| Balıklar | `[KARAR]` Turna (en çok), yayın, sazan, perch (tatlı su levreği), sudak (zander). "Çeşitleri" olsun. Turna popülasyonu diğerlerinden belirgin fazla olmalı. |
| İlerleme | `[KARAR]` Hem para hem seviye (XP) |
| Tutulan balık | `[KARAR]` **Sat**, **bırak (catch & release)** veya **trofe odasına koy** |
| Envanter | `[KARAR]` `Tab` ile açılan envanter/ekipman ekranı |
| Hava / zaman | `[KARAR]` Hava durumu + gün/gece döngüsü |
| Görevler | `[KARAR]` Görevler / günlük hedefler |
| Rekabet | `[KARAR]` En büyük balık liderlik tablosu, arkadaşlarla canlı turnuva, haftalık etkinlik/sezon |
| Asset | `[KARAR]` Hazır asset'ler (Fab) + kendi düzenlemem |
| Geliştirici | `[KARAR]` Tek kişi, günde ~1-3 saat, yeni başlayan |
| Bilgisayar | Orta seviye ekran kartı (GTX 1650-1660 / RTX 2050 sınıfı). Performans baştan dikkat noktası. |

---

## 3. Teknik Kararlar ve Kurallar

### 3.1 Dil ve araçlar
- Oyun mantığı **C++** ile yazılır. Cursor, Blueprint (`.uasset`) dosyalarını **okuyamaz/yazamaz**. Blueprint yalnızca zorunlu editör işleri için (materyal bağlama, UI yerleşimi vb.) kullanılır.
- Kod, yorum ve değişken isimleri **İngilizce**. Açıklamalar proje sahibine **Türkçe** verilir.
- Windows için Visual Studio (C++ ile oyun geliştirme iş yükü) kurulur. Derleme Visual Studio/UBT üzerinden yapılır, Cursor kod düzenleme için kullanılır.
- UE sürümü: Epic Launcher'daki **güncel kararlı (stable) UE5** sürümü seçilir ve **proje boyunca sabitlenir**. API'ler sürümler arası değişir, emin olmadığında belgeyi kontrol et ve bunu söyle.
- Sürüm kontrolü: **Git + Git LFS** ilk günden. `.gitignore`: `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, `.vs/`.

### 3.2 Mimari ilkeler
- **Multiplayer-aware yaz (Faz 1'den itibaren):** Oyun durumu **sunucuda** tutulur (server-authoritative). İstemci input gönderir ve sonucu gösterir. Solo oyun = tek oyunculu "listen server". Böylece multiplayer'ı sonradan eklemek yeniden yazma gerektirmez.
- Replication'a uygun: `UPROPERTY(Replicated)`, `Server`/`Client` RPC'leri, `GetLifetimeReplicatedProps`. Faz 1-4'te ağ testi şart değil ama sınıflar buna göre tasarlanır.
- **Data-driven:** Balık, ekipman, göl, tekne, görev verileri `DataAsset` veya `DataTable` ile tutulur. Kod içine sabit sayı gömülmez.
- **Kayıt sistemi:** `USaveGame`. Oyuncu profili (para, XP, envanter, trofe odası, ayarlar) yerel kaydedilir.
- **Girdi:** Enhanced Input (klavye+fare ve gamepad aynı eylemlerle). Menü/UI için gamepad ile gezilebilen yapı (`Common UI` eklentisi `[ÖNERİ]`).

### 3.3 Performans (kritik, orta seviye GPU)
- Hedef: 1080p, orta ayarlarda **stabil 60 FPS** (kendi bilgisayarında ölç).
- Erken kararlar `[KARAR]`: **Nanite açık** (Fab asset'leri için), **Lumen kapalı** (GI: None, yansıma: Screen Space), Virtual Shadow Maps yerine daha hafif gölge, ray tracing / path tracing / Substrate kapalı, ağır post-process yok. Gerçekçilik için texture/materyal kalitesi ve iyi aydınlatmaya yaslan. Ölç, sonra yükselt.
- Her yeni görsel özellikten (su, sis, yoğun bitki örtüsü) sonra FPS kontrol et. `stat fps`, `stat unit` komutları.
- Scalability (Düşük/Orta/Yüksek/Epic) ayar menüsü Faz 7'de, ama ayarlar hazır kurulmalı.

---

## 4. Oynanış Sistemleri

### 4.1 Balık tutma akışı
1. **Hazırlık:** Envanterden olta, makara, misina, (gerekirse) çelik tel/leader, yem ya da suni yem seç.
2. **Atış:** Basılı tut → güç ayarla → bırak. Mesafe; olta sınıfı, misina ve yem ağırlığına bağlı.
3. **Toplama / bekleme:** Suni yemde makarayla çekme hızı/ritmi önemli. Doğal yemde bekleme.
4. **Isırma:** Görsel + ses + (gamepad) titreşim ile bildirilir. Zamanında tepki verilmezse balık kaçar.
5. **Mücadele (simülasyon) `[KARAR]`:**
   - Balık çeker, misinada **gerilim** oluşur.
   - Oyuncu **drag** (fren) ayarlar ve makarayı çeker/bırakır. Olta ucu **gerilime göre eğilir** (görsel geri bildirim).
   - Gerilim, misinanın dayanım sınırını **belirli süre** aşarsa misina kopar. Misina gevşek kalırsa balık iğneyi atabilir.
   - Balığın **dayanıklılığı (stamina)** çekmeyle tükenir. Sıfıra yaklaşınca yaklaştırılıp sudan alınır.
   - Balığa özel davranışlar `[ÖNERİ]`: kaçış atılımı (run), baş sallama, dibe/otlara dalma, yorulma.
6. **Sudan alma:** Kısa animasyon ve sonuç ekranı (tür, boy, ağırlık, nadirlik).
7. **Karar:** **Sat / Bırak / Trofe odasına koy.**

Zorluk modları `[ÖNERİ]`: **Rahat** modda drag otomatik desteklenir, kopma toleransı yüksektir. **Gerçekçi** modda tam simülasyon.

### 4.2 Ekipman sistemi `[KARAR]` (kategoriler `[ÖNERİ]`)
Kullanıcı balık türüne göre farklı ekipman kullanır. Parçalar:
- **Olta (rod):** güç sınıfı, esneklik (action), azami yük.
- **Makara (reel):** azami drag, çekme hızı.
- **Misina (line):** tip (mono/örgü/fluorokarbon), kopma dayanımı, esneme. Turna için **çelik tel/leader** (yoksa dişle kesilme).
- **Yem:** suni yemler (kaşık, jig, wobbler vb.), doğal yemler.
- **Aksesuar:** kepçe, iğne çıkarıcı, vb. (sonra).

Örnek takımlar (balık türüne göre):
| Takım | Uygun olduğu balıklar |
|---|---|
| LRF (ultra hafif) | Perch, küçük sudak |
| Spin (orta) | Perch, sudak, küçük turna |
| Ağır spin / turna takımı | Turna, büyük sudak |
| Sazan takımı (yemli) | Sazan |
| Ağır yayın takımı | Yayın |

Yanlış takım kullanılırsa balık tutulabilir ama **verim düşer** veya **misina/olta zorlanır** `[ÖNERİ]`.

### 4.3 Envanter `[KARAR]`
- **`Tab`** ile açılır (PUBG tarzı). Sekmeler: **Ekipman (loadout)**, **Çanta (yem/eşya)**, **Balıklar (bu oturumda tutulanlar)**, **Trofe odası** önizlemesi.
- Slot tabanlı, ağırlık sistemi yok `[ÖNERİ]`. Çanta yükseltmeleriyle slot artar.
- Hızlı takım değiştirme için kısa yol tuşları (gamepad'de radyal menü `[ÖNERİ]`).

### 4.4 Balık, ekonomi ve ilerleme
- Tutulan her balığın: tür, **ağırlık, boy**, nadirlik, göl, saat/hava bilgisi kaydedilir.
- **Sat:** Ağırlık ve türe göre **para**. **Bırak:** Para yok, ama **XP/itibar bonusu**. **Trofe odası:** Rekor veya seçilen balıklar sergilenir.
- **Para:** ekipman, tekne, yem satın alma. **XP/Seviye:** göl, ekipman ve tekne kilidini açar.
- Ekonomi sayıları `DataTable`'da tutulur ve kolay ayarlanır. Dengeyi oynayarak bul.

### 4.5 Görevler `[KARAR]`
- Günlük hedefler (örn. "3 turna tut", "bırakarak XP kazan") + uzun vadeli görevler. Ödül: para, XP, kozmetik değil (ekstralar sonraya).

### 4.6 Hava ve gün/gece `[KARAR]`
- Saat ve hava balığın **aktivitesini** etkiler `[ÖNERİ]`: örn. turna sabah/akşam, bulutlu günde daha aktif.
- Dinamik gökyüzü, güneş ışığı, sis, yağmur. Ağır performans maliyeti olabilir, ölçerek ekle.

### 4.7 Rekabet `[KARAR]`
- **Liderlik tablosu:** Tür başına en büyük balık (Steam Leaderboards, Faz 6).
- **Canlı turnuva:** Arkadaş odasında süreli yarışma (en ağır toplam / en büyük balık).
- **Haftalık etkinlik / sezon:** Dönen hedefler.
- Hile riski: Liderlik tablosu için sonuç **sunucu tarafında doğrulanmalı** `[ÖNERİ]`. İlk sürümde yerel güven kabul edilebilir, Faz 6'da ele alınır.

### 4.8 Multiplayer `[KARAR]`
- 2-4 oyuncu, arkadaşlarla oda. Biri oda kurar (host), diğerleri katılır.
- Her oyuncunun profili/ilerlemesi kendi bilgisayarında. Oyun içi balık/yakalama sonuçları host tarafından doğrulanır.
- **Faz 1'den itibaren** server-authoritative yaz (3.2). Çoklu oyuncu **Faz 5**'te devreye alınır.
- Steam bağlantısı için Steam Online Subsystem / Steam Sockets `[ÖNERİ]`, Faz 5'te araştırılır.

---

## 5. İçerik

### 5.1 Üç başlangıç gölü `[ÖNERİ]` (isimler ve detay değişebilir)
| # | Fikir | Odak |
|---|---|---|
| 1 | Sığ, sazlıklı orman gölü | **Kıyıdan** balıkçılık, turna yetiştirme alanı (öğretici göl), perch, sazan |
| 2 | Sisli göl / nehir ağzı | **Kıyı + kürek/motorlu tekne**, turna, sudak, perch |
| 3 | Büyük derin göl | **Tekne** odaklı, büyük turna, sudak, yayın |

### 5.2 Balıklar `[KARAR]`
- **Turna (Pike):** En fazla popülasyon, çeşitli boy/nadirlik, "yıldız balık".
- **Perch, Sudak (Zander), Sazan, Yayın:** Her birinin davranışı, gücü ve tercih ettiği ekipman farklı.
- Her türün "çeşitleri" (boy sınıfları, nadir varyantlar) tanımlanır `DataAsset` olarak.
- Balık yapay zekâsı hafif tutulur `[ÖNERİ]`: tek tek fizik simülasyonu yok. Bölge bazlı **popülasyon + spawn tabloları**, saat/hava/yem uyumuna göre ilgi ve ısırma olasılığı.

### 5.3 Tekneler `[KARAR]`
- Kürek → Motorlu → Büyük tekne (kademeli, para + seviye ile açılır).
- Tekne: su üzerinde sürme, **demir atma**, tekneden balık tutma. Su/yüzdürme için UE **Water** eklentisi `[ÖNERİ]`.
- Sonar/balık bulucu, trolling gibi şeyler MVP dışı (sonraya).

---

## 6. UI ve Kontrol
- `[KARAR]` Klavye+fare ve gamepad. Tüm menüler her ikisiyle de gezilebilmeli.
- Minimal HUD (chill): gerilim göstergesi sadece mücadelede, geri kalanı sade.
- Ayarlar menüsü: grafik kalitesi, ses, kontrol, zorluk modu, dil `[ÖNERİ]`.

---

## 7. Yol Haritası (aşamalar)

Kural: **Bir aşama bitmeden bir sonrakine geçme.** Yeni fikir gelirse "hangi aşamaya ait?" diye sor ve Karar Günlüğü'ne yaz.

### Faz 0: Hazırlık ve öğrenme
- UE5 + Visual Studio kurulumu, Cursor ayarı, Git + LFS, ilk C++ projesi.
- FPS karakter, Enhanced Input (klavye+fare ve gamepad).
- **Bitti sayılır:** Boş bir sahnede yürüyen/bakan karakter, 60 FPS, repo hazır.

### Faz 1: Dikey dilim (solo, çok küçük)
- **1 göl, kıyıdan balıkçılık, 1 tür (turna).**
- Su, gökyüzü, atış, misina, ısırma, **mücadele simülasyonunun ilk sürümü**, balığı yakalama ekranı.
- Server-authoritative sınıf yapısı kurulur (henüz ağ testi yok).
- **Bitti sayılır:** 10 dakika oynayınca "eğlenceli mi?" sorusuna evet diyebiliyorsun.

### Faz 2: Oyun döngüsü
- `Tab` envanteri, 3-4 ekipman çeşidi, para + XP, **sat/bırak/trofe**, kayıt/yükleme.
- 2. ve 3. tür (perch, sudak).
- **Bitti sayılır:** Tut → sat → daha iyi ekipman al → daha büyük balık tut döngüsü çalışıyor.

### Faz 3: İçerik
- 3 göl, 5 balık türü, tüm ekipman kategorileri, hava + gün/gece, görevler/günlük hedefler.

### Faz 4: Tekne
- Kürek, motorlu, büyük tekne; tekneden balıkçılık.

### Faz 5: Multiplayer
- 2-4 oyuncu odası, Steam oturumu, replication, senkron balık tutma ve satış.

### Faz 6: Rekabet
- Liderlik tablosu (Steam Leaderboards), canlı turnuva, haftalık etkinlik/sezon, sunucu tarafı doğrulama.

### Faz 7: Cila ve Steam
- Performans ve grafik ayarları, gamepad cilası, ses/müzik, Türkçe + İngilizce `[ÖNERİ]`, Steamworks, mağaza sayfası, kapalı test.

---

## 8. MVP Dışı (şimdilik yapma)
Karakter özelleştirme (kıyafet), sonar/balık bulucu, trolling, büyük sunucu/MMO tarzı çok oyunculu, mod desteği, mobil/konsol, dedicated server.

---

## 9. Açık Sorular (ilerde karar verilecek)
- Fiyat ve ticari model (tek seferlik satış mı, DLC mi?).
- Dil desteği kapsamı.
- Ses/müzik kaynağı (hazır paket mi, sipariş mi?).
- Ek göller, bölgeler ve yeni türler (ilk sürüm sonrası).

---

## 10. Cursor Çalışma Kuralları
(Kısa ve her sohbette otomatik okunan sürümü proje kökündeki **AGENTS.md** dosyasındadır. İkisi çelişirse AGENTS.md geçerli.)

1. **Türkçe konuş**, kod/yorum/değişken adları İngilizce.
2. Proje sahibi **yeni başlayan**. Her adımdan önce 1-3 cümleyle ne yapacağını açıkla. Yeni bir kavram ilk kez geçtiğinde basitçe öğret.
3. **Tam, çalışır kod ver.** Hangi dosyaya gittiğini açıkça yaz. Parça parça "buraya ekle" yerine tüm değişen fonksiyon/dosyayı ver.
4. Blueprint/`.uasset` düzenleyemezsin. Editörde yapılacak adımları **numaralı, tıklama düzeyinde** yaz.
5. **Aşamaya sadık kal.** Şu an hangi fazdayız? Faz dışı bir istek gelirse "bu Faz X'e ait, şimdi mi yapalım?" diye sor.
6. Her faz bitince ve büyük her adımda **Git commit** öner.
7. Derleme/çalışma hatasında **tam hata mesajını** iste, tahminle kod değiştirme.
8. Yeni görsel/ağır özellikten sonra **FPS ölçtür** (3.3).
9. Oyun durumunu **sunucuda** tut, istemci sadece girdi ve görüntü (3.2). Balık, ekipman, göl verileri **DataAsset/DataTable**.
10. UE API'sinden emin değilsen **söyle**, uydurma. Sürüm farkı olabilir.
11. Verilen her karar ve değişiklik aşağıdaki **Karar Günlüğü**'ne yazılır.

---

## 11. Cursor ve Araç Kurulumu (Faz 0 kontrol listesi)

### A. Zorunlu (Faz 0)
1. **Epic Games Launcher → Unreal Engine 5.** Kararlı (stable) en son sürümü seç ve sabitle. Launcher'da hata ayıklama sembollerini (editor symbols for debugging) de kur.
2. **Visual Studio 2026 (Community, 18.x)** + "Game development with C++" iş yükü. MSVC, Windows SDK ve .NET sürümleri seçtiğin UE sürümünün gereksinimleriyle uyumlu olmalı. Kesin kaynak: `<UE klasörü>\Engine\Config\Windows\Windows_SDK.json` (UE 5.8 için VS 2026 en az 18.0, tercih edilen MSVC 14.50.35723+, ek bileşenler: `VC.14.50.18.0.x86.x64` ve `.ATL`, Windows 11 SDK 22621).
3. **Cursor çalışma alanını oluştur:**
   - UE Editor → Editor Preferences → General → Source Code → **Source Code Editor = Visual Studio Code**, editörü yeniden başlat.
   - Tools → **Generate Visual Studio Code Project** (UE 5.8'de menü adı bu; ya da `.uproject` sağ tık → Generate Project Files).
   - Cursor'da klasörü değil, **`.code-workspace` dosyasını** aç (File → Open Workspace from File). Bare klasör build görevlerini getirmez.
4. **Eklentiler:** C/C++ (Cursor önerirse Anysphere sürümü), C#, ve tavsiye edilen **clangd**. clangd kullanırsan MSVC IntelliSense'i kapat (çakışır).
5. **clangd için `compile_commands.json`** (opsiyonel ama F12/otomatik tamamlama için çok işe yarar): `UBT -Mode=GenerateClangDatabase` `clang-cl.exe` ister, bu projede yok. Onun yerine UE'nin ürettiği `.vscode/compileCommands_PikeHunter.json` dosyasını `PikeHunter/compile_commands.json` olarak kopyala ve `PikeHunter/.clangd` ile `/std:c++20` ekle (Karar Günlüğü 2026-11-23).
6. **Derleme:** Ctrl+Shift+B → `<Proje>Editor Win64 Development`.
7. **Hata ayıklama (debug):** Visual Studio'da. `.sln` aç → Debug → Attach to Process → `UnrealEditor.exe`. (Cursor'da MS C++ debugger çalışmaz.)
8. **Git + Git LFS:** `.gitignore` (Binaries, Intermediate, Saved, DerivedDataCache, .vs) ve `.gitattributes` (uasset, umap, png, wav, fbx vb. LFS'e). Cursor'a ilk görev olarak yazdır.
9. **Kural dosyası:** `AGENTS.md` proje köküne (Cursor otomatik okur). `.cursor/rules/` içine düz `.md` koyma, yok sayılır. Orada `.mdc` formatı gerekir.

### B. Skill'ler (opsiyonel, Faz 0 bittikten sonra)
Skill, agent'a belirli bir konuda uzman rehberi veren `SKILL.md` klasörüdür. Cursor `.cursor/skills/<isim>/` içinden yükler ve `/isim` ile çağrılır.
- **quodsoler/unreal-engine-skills:** 27 UE C++ skill'i (gameplay, networking, animasyon vb.). Önce `npx skills add quodsoler/unreal-engine-skills --list` ile listeyi gör, **sadece** gerekenleri kur (temel C++, gameplay framework, networking/replication, input).
- **gamedev-skills/awesome-gamedev-agent-skills → `unreal-cpp-gameplay`:** UE 5.4+ için reflection makroları ve Gameplay Framework rehberi.
- Bunlar üçüncü taraf. Agent skill içeriğini talimat gibi izler, bu yüzden **kurmadan önce SKILL.md'yi oku**, anlamadığın veya garip bir şey varsa kurma.

### C. MCP (opsiyonel, Faz 1 başında)
MCP, agent'ın **açık Unreal Editor'ü** doğrudan okuyup yönetmesini sağlar (level'deki aktörleri görmek, editör işleri). Blueprint/asset işlerinde "tıklama tarifi" ihtiyacını azaltır.
- **Epic'in kendi deneysel Unreal MCP eklentisi:** Edit → Plugins'ten "Unreal MCP" ve "All Toolsets" açılır. Konsolda `ModelContextProtocol.StartServer`, sonra `ModelContextProtocol.GenerateClientConfig Cursor`. Cursor'da Settings → Tools & MCPs → `unreal-mcp` aç. Deneysel, araç listesi değişebilir. Bulduğum anlatım UE 5.8 üzerinden, kendi sürümünde var mı kontrol et.
- **EngineWire (üçüncü taraf, açık kaynak):** UE 5.0-5.8 desteği, token + yetki kapsamı (Read/Write/Destructive/Admin) + riskli işlemlerde onay modeli var. Fab'dan veya GitHub'dan kurulur.
- **Güvenlik kuralları:** MCP açmadan **önce commit**. Cursor'da araç çağrılarını **otomatik onaylama**, her birini sen onayla. Editör açık kalmalı, orta GPU'da editör + Cursor birlikte ağır olabilir.

## Karar Günlüğü
- 2026-11-22: GDD v1 oluşturuldu. Motor UE5, solo öncelikli + 2-4 kişi co-op, Steam hedefi, simülasyon mücadele, 3 İskandinav teması göl, 5 balık türü, sat/bırak/trofe, para+XP.
- 2026-11-22: Cursor kural dosyası AGENTS.md eklendi. Skill ve MCP kurulumu opsiyonel: skill'ler Faz 0 sonrası, MCP Faz 1 başında.
- 2026-11-22: Proje ve motor C: diskinde yer az olduğu için D: diskine kuruluyor. Repo kökü: `D:\pike-hunter`, UE kurulumu: `D:\UnrealEngine`. (UE `.uproject` klasörü `D:\pike-hunter\PikeHunter\` olacak.)
- 2026-11-22: İlk proje şablonu: First Person (C++), Starter Content kapalı, Raytracing kapalı. Proje adı: `PikeHunter`.
- 2026-11-22: Git + Git LFS kuruldu. `.gitignore` ve `.gitattributes` (uasset/umap lockable, png/wav/fbx vb. LFS) proje dosyalarından önce eklendi.
- 2026-11-22: **UE sürümü sabitlendi: 5.8.4** (`++UE5+Release-5.8`, CL 58902052). Kurulum yolu: `D:\UnrealEngine\UE_5.8`. Proje boyunca bu sürüm kullanılır, güncelleme yapılmaz.
- 2026-11-22: Render baseline: GI = None (0), yansıma = Screen Space (2), Virtual Shadow Maps, Lumen HW RT, ray tracing, path tracing ve Substrate **kapalı** (UE 5.8.4 `EngineTypes.h` ile değerler doğrulandı). **Nanite açık kalır** (sebep: Fab asset'leri). Her özellik sadece FPS ölçülerek ve proje sahibine sorularak açılır. Not: GDD 3.3'teki "Nanite kapalı başla" önerisinin yerine bu karar geçerlidir.
- 2026-11-22: Visual Studio **2026 Community 18.12.1** kullanılıyor (GDD'deki "2022" ifadesi düzeltildi). Kurulu MSVC: 14.50.35717 ve 14.52.37025, Windows SDK: 10.0.26100.0. İlk derlemede toolset seçimi izlenecek (ayrıntı sohbette).
- 2026-11-23: İlk komut satırı derlemesi (`PikeHunterEditor Win64 Development`) **başarılı**: 0 hata, 0 uyarı, 82 sn. UBT, `MSVC\14.50.35717` klasörünü ve Windows SDK 10.0.26100.0'ı seçti. MSVC değişikliği (VS 2022 / ATL ekleme) **gerekmedi**.
- 2026-11-23: Cursor C++ kod desteği kararı: Anysphere C/C++ eklentisi (clangd içerir) + C#. `UBT GenerateClangDatabase` (clang-cl yok) kullanılmaz. UE'nin VS Code derleme veritabanı proje köküne `compile_commands.json` olarak kopyalanır (gitignore'da), `PikeHunter/.clangd` dosyası `/std:c++20` ekler (UE veritabanında standart bayrağı yok, clangd C++14'e düşüp sahte hata veriyordu). Yeni `.cpp`/`.h` eklenince kopya yenilenir.
- 2026-11-23: Uzak yedek: GitHub **private** depo `renutsu482/pike-hunter`, HTTPS ile. GitHub Free LFS kotası 10 GiB depolama + 10 GiB/ay bant genişliği (güncel `.git` ~150 MB). Büyük Fab asset'leri eklenmeden önce kota tekrar kontrol edilir.
- 2026-11-23: **Python editör betikleri açıldı** (Recep'in kararı, ıslak yöntem yerine hız için). `PythonScriptPlugin` (Beta) ve `EditorScriptingUtilities` (Beta) `PikeHunter.uproject`'te yalnızca Editor hedefi için etkin. Çalıştırma: `Tools\run_ue_python.ps1` (editör kapalıyken, `UnrealEditor-Cmd.exe -run=PythonScript`). Betikler `Tools/ue_python/` altında, Git'te. Çalıştırmadan önce commit atılır. MCP eklentisi (`ModelContextProtocol`, Experimental) şimdilik açılmadı, gerekirse sonra değerlendirilir.
- 2026-11-23: **Faz 0 tamamlandı.** Ölçüt sağlandı: klavye+fare ile yürüyen/bakan karakter, 118.88 FPS (hedef 60), repo hazır ve GitHub'da yedekli. Gamepad testi Faz 1'de Enhanced Input kurulurken yapılacak. Sırada Faz 1.
- 2026-11-23: **Isırma (Adım 1.4) kararı:** yem suya girince 4-12 sn rastgele bekleme, ısırınca 1.5 sn tepki penceresi (R / gamepad Face Button Left ile iğne takma, `Hooked`), tepki yoksa balık kaçar ve yeni bekleme başlar. Süreler `UFishingRodData`'da (ileride balık/göl verisine taşınacak). Ses ve gamepad titreşimi cila aşamasına bırakıldı.
- 2026-11-23: **Çalışma düzeni kararı (Recep):** Claude Recep'in bilgisayarını computer use ile kullanmaz. Her şey terminalden otomatik: Python commandlet betikleri, `Build.bat`, başsız oyun testleri (`pike.fishing.autotest`, `docs/HEADLESS_TEST.md`). Claude görevleri Cursor'a Cursor CLI ile (`Tools/run_cursor_task.ps1`, canlı log `PikeHunter/Saved/cursor_live.log`) gönderir. Commit'ler adım/faz sonlarında atılır.
- 2026-11-23: **Faz 1 tamamlandı (kod).** Göl haritası (Python ile üretildi), su, atış, ısırma, mücadele v1 (gerilim/drag/makara/stamina, UMG HUD), yakalama ekranı (tür/boy/ağırlık/nadirlik, Tut/Bırak). Başsız testler geçti (`docs/HEADLESS_TEST.md`). "10 dakika eğlenceli mi?" ölçütünü Recep oynayarak sonradan değerlendirecek, Faz 2'ye geçmeyi kendisi istedi.
- 2026-11-23: **Faz 2 kararları (Recep):** Mağaza **menü mağazası** (Tab envanterinde Shop sekmesi). İlk adım: para, XP ve Sat/Bırak/Trofe kararı, oyuncu profili. Ardından kayıt/yükleme, envanter ve ekipman verisi, ekipman etkileri, 2. ve 3. tür (perch, sudak).
- 2026-11-24: **Faz 2 tamamlandı (kod).** Para/XP/seviye (formüller: fiyat = ağırlık × kg fiyatı × nadirlik, XP boy ve nadirliğe göre), Sat/Trofe/Bırak, `USaveGame` kaydı (sürümlü, otomatik), 4 kategori × 3 ekipman ve menü mağazası (Tab: Inventory / Shop), ekipman etkileri (olta atış ve ısırma penceresi, makara drag/güç/hız, misina kopma/uzunluk, yem ısırma süresi/tür çekimi/boy), 3 tür (turna, perch, sudak). Tempo hedefleri **medyana** göre ölçülür (ortalama çarpık boy dağılımında yanıltıcı): 150 coin ≈ 6-10, seviye 6 ≈ 18-30, 450 coin ≈ 20-35 yakalama. Faz 2 "eğlenceli mi/denge" değerlendirmesini Recep oynayarak yapacak.
- 2026-11-25: **Faz 3 tamam (gece, Recep uyurken, kesintisiz çalışma izniyle).** Kararlar: göller veri tabanlı (ULakeCatalog, tür ağırlık tablosu, seviye kilidi, göle özel hava ağırlıkları), gün/gece + hava sunucu yetkili (ATimeWeatherActor, 24 dk gün), aktivite saat/hava/yeme göre (tür başına eğriler), 5 tür (pike, perch, zander, carp, catfish), 5 ekipman kategorisi (Rod, Reel, Line, Lure, Leader), diş kesmesi (çelik tel), görevler (kalıcı + günlük 3, UTC gününe göre), Journal ve Trophies sayfaları (trofe satışı %60, XP yok), Tab 6 sayfa. Göl 2 ve 3 Python üreteciyle (uild_lake_variant.py), kıyıdan oynanır; tekne Faz 4. FPS (GTX 1660 Ti, 1080p): ~125-127 FPS üç gölde. Kayıt SaveVersion 6. Her kalıcılık çifti art arda koşulur.
- 2026-11-25: **Faz 4 (Tekne) tamam (kod + içerik, Recep uyurken).** Kararlar: tekne = 6. ekipman kategorisi (`boat_none/rowboat/motor/cruiser`, Lv 1/3/6/10), hareket verisi ayrı `UBoatCatalog`; sunucu yetkili replike `ABoat` + saf `FBoatSim` (gaz/fren/dümen, kıyıya çıkmaz); binme/inme yalnız iskelede (`ABoatDock`, B tuşu / gamepad Back); hızlıyken (>60 cm/s) atış yok, teknedeyken göl değiştirilemez; **açık su bölgeleri** (yalnız tekneden atılan yem bölge içine düşerse tür ağırlıkları ve büyük balık şansı değişir, `far_reef` yalnız hızlı tekneyle açılır). Kayıt SaveVersion 7. Başsız modlar 40–44 + eski modlar geçti; FPS iskeleli göllerle 105–124 (60 hedefi aşılıyor). Görülmedi: gerçek sürüş hissi, kamera, dalga/yalpa görseli, bölge HUD'u, gamepad.
- 2026-11-25: **Faz 5 (Multiplayer) tamam (kod, başsız testler; Recep uyurken).** Kararlar: host = listen server, tüm oyun mantığı host'ta; her oyuncunun profili **kendi diskinde**, bağlanınca host'a parçalı yüklenir, host doğrular (sınırlar, katalog kontrolü, tek yükleme) ve değişimleri anlık görüntü olarak geri yollar; oturumlar Online Subsystem arayüzüyle (şimdi Null/LAN, Steam Faz 7'de yalnız yapılandırma), en çok 4 oyuncu, oyun sürümü uyuşmazsa katılım yok; iki-dört süreçli başsız ağ testleri (`Tools\run_net_test.ps1`, net mod 1–5). Görülmedi: gerçek Steam bağlantısı, gerçek gecikme, karakter gövdesi (yok), ses.
