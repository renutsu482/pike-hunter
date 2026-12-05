# Gerçekçi asset planı (Faz 15.4) — araştırma sonucu, 2026-12-05

Kural: sadece CC0 / ticari kullanıma uygun; indirilenler `PikeHunter/Content/...` altına alınır, lisans notu `docs/FAB_ASSETS.md`'ye yazılır. Poly Haven API: `https://api.polyhaven.com/files/<id>` (az sayıda hedefli indirme, toplu kazıma yasak). ambientCG: `https://ambientcg.com/get?file=<id>_2K-JPG.zip`.

## Hemen yapılabilir (CC0, giriş gerekmez)
1. **HDRI gökyüzü** (Poly Haven): `lakeside_sunrise` (şafak, göl), `kloofendal_overcast_puresky` (bulutlu), `qwantani_dusk_2_puresky` (alacakaranlık), `forest_slope` (orman sabahı). → gökyüzü/ışık gerçekçiliği, en büyük kazanç.
2. **Zemin PBR dokuları**: `forest_floor`, `brown_mud`, `aerial_sand` (ıslak kum), `pebble_ground_01`, `gravel_ground_01`, ambientCG `Ground106`, `Gravel041`, `Grass004` → arazi (`M_LakeTerrain_Simple`) için.
3. **Kayalar**: `rock_moss_set_01/02`, `boulder_01`, `rock_face_01` (ağır; LOD/Nanite). Kıyı kayaları için yosunlu olanlar Kuzey göline uyar.
4. **Odun**: `dead_tree_trunk_02`, `bark_debris_01`, `pine_roots`; ağaç kabuğu `bark_willow`, `bark_brown_01`.
5. **İskele/ahşap**: loafbrr "Modular Wooden Docks" (CC0, itch.io, 151 MB; elle indirme sayfası) + Poly Haven `brown_planks_03/04/05` dokuları.
6. **Küçük objeler**: `ocean_buoy`, `Barrel_01`, `old_military_crate`, `Lantern_01`, `metal_tool_chest` (olta kutusu yerine).

## Boşluklar (ücretsiz gerçekçi yok)
- **Balıklar (turna/levrek/sudak/sazan/alabalık):** ücretsiz, gerçekçi, oyun-hazır CC0 model YOK. Seçenekler: (a) Fab "River Fish Pack" (turna+levrek+sudak, animasyonlu, ücretli, fiyat doğrulanmadı) — **Recep karar verir/satın alır**; (b) CC0 sazan taraması (Sketchfab, giriş gerekir, 3.4M üçgen → sadeleştirme+rig); (c) mevcut prosedürel balıkların dokusunu/silüetini iyileştirmek (Claude yapar).
- Olta/makara/yem: gerçekçi CC0 yok → mevcut prosedürel modeli geliştirmeye devam (Claude).
- Tekne: gerçekçi CC0 yok (ücretli ~7–20 USD CGTrader/Fab) → prosedürel tekneyi iyileştir veya Recep satın alsın.
- Sazlık/kamış: Poly Haven'da yok → mevcut prosedürel kamışlar.

## Lisans uyarıları
- Kuha (sudak) modeli CC BY-NC-SA → ticari kullanılamaz, KULLANMA. OpenGameArt tekneleri CC-BY/CC-BY-SA → kullanma.
