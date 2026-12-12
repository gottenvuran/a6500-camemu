# Kamera GBC emülatörü: tasarım

Tarih: 2026-12-12

## Ne ve neden

Sony a6500'de (Android 4.1.2) çalışan bir Game Boy / Game Boy Color emülatörü. Amaç, kullanıcının kendi oyun dosyalarını kamerada oynayabilmesi. Kamera dik tutulur; ekran bir Game Boy gibi düzenlenir.

Uygulama adı "CamEmu", paket `dev.camemu`. Ad nötr seçildi; Nintendo'nun marka adları uygulama adında kullanılmaz.

## Hedefler

- `.gb` ve `.gbc` oyunlarını tam hızda (~59,7 kare/sn emülasyon) oynatmak.
- Ekranın 30 fps'si sınırı nedeniyle her ikinci kare gösterilir.
- Dikey ekran: oyun görüntüsü üstte 3 kat büyütülmüş (480x432), altta dokunmatik Select ve Start.
- Fiziksel tuşlarla oynama (kullanıcının kararı):
  - yön tuşları = Game Boy yön tuşları,
  - Fn = A, AEL = B,
  - MENU = menü.
- Ses kameranın hoparlöründen. Teker ses düzeyini ayarlar.
- Oyunların kendi kayıtları (pil kaydı) ve bir hızlı kayıt yuvası (durum kaydı), hafıza kartında.
- Kartın `GBC` klasöründen oyun listesi.

## Hedef olmayanlar

- Bluetooth ses (kamerada mümkün değil, araştırıldı).
- Çoklu oyuncu / link kablosu, Super Game Boy kenarlıkları, hile kodları, hızlı ileri sarma, filtreler.
- Game Boy Advance.
- Yatay ekran.
- Oyun indirme. Uygulama ROM indirmez, ROM içermez. Kullanıcı kendi dosyalarını karta koyar.

## Olmaması gerekenler

Bunlar olursa, oyun "çalışsa" bile başarısız sayılır:

- Kameranın çökmesi ya da yeniden başlaması.
  - Sony ses oturumu açıkken uygulama ölürse kamera çöker. Ses oturumu yalnızca oyun oynarken açık olur. Her çıkış yolunda (menü, MENU, Çık, `onPause`) önce düzgünce kapatılır. Kurulum ve yeniden başlatma yalnızca son ses satırı "Sony audio closed" iken yapılır.
- Bir oyunun kaydının kaybolması.
  - Pil kaydı, oyundan çıkışta, menü açılınca ve `onPause`'da karta yazılır.
  - Yazma önce geçici dosyaya, sonra yeniden adlandırma ile yapılır; yarım kalan yazma eski kaydı bozmaz.
- Kameranın 891 KB'lık `/data/data` RAM diskine büyük dosya yazılması. Kayıtlar kartta durur.
- Görüntünün kaymaya ya da yırtılmaya varacak kadar yavaş olması (hedef: ekranda ~30 fps, ses kesintisiz).

## Kısıtlar

- 4 × Cortex-A5, ~450 MHz:
  - NEON yok, donanım bölmesi yok.
  - C kodu `-mfpu=vfpv3-d16` ile derlenir.
  - `scripts/check-no-neon.sh` sıfır göstermeli.
- `getrandom` yok.
- Ekran 640x480 RGB565, ~30 Hz.
  - Glowfly'dan: ANativeWindow'a doğrudan çizim 30 fps'ye ulaşıyor.
  - CamTube'dan: SurfaceView'in üstüne Java görünümü koymak her karede iki katmanlı birleştirmeye yol açıp fps'yi düşürüyor. Oyun ekranında Java görünümü olmaz; Select/Start da yerel kodla çizilir.
- Ses: CamTube'daki Sony ses yolu (48 kHz, AU başına 1440 kare). Sony arayüzleri yalnızca CamTube'da çalıştığı doğrulanmış biçimde, tahmini parametre olmadan çağrılır.
- Hafıza kartı `Environment.getExternalStorageDirectory()` ile bulunur. `READ_EXTERNAL_STORAGE` ve `WRITE_EXTERNAL_STORAGE` izinleri gerekir. adb kabuğu kartı okuyamaz, uygulama okuyabilir.

## Yaklaşımlar

1. **Walnut-CGB (seçilen).**
   - MIT lisanslı, tek dosyalık C kütüphanesi. Peanut-GB'nin GBC destekli, hıza odaklı hâli.
   - Ses için Peanut-GB'nin MIT lisanslı `minigb_apu` modülü.
   - Çok zayıf cihazlarda çalıştığı biliniyor. Doğruluğu Gambatte'den düşük, proje yeni.
   - Kullanıcı bu seçeneği seçti.
2. **Gambatte.** Daha doğru ve olgun, ama GPLv2 (uygulama GPL olur) ve C++. Bu işlemcide tam hıza yetişip yetişmeyeceği ölçülmeden bilinmiyor. Walnut-CGB bir oyunda yetersiz kalırsa yedek seçenek.
3. **Sıfırdan emülatör.** Elendi: çok uzun sürer ve hatalı olur.

Çekirdek, uygulamanın geri kalanından ince bir arayüzle ayrılır (bir kare çalıştır, tuş durumu, ses örnekleri, kayıt belleği, durum kaydet/yükle). Böylece gerekirse çekirdek değiştirilebilir.

## Ekranlar

### Oyun ekranı (dikey, kamera tutamak aşağıda)

```
┌────────────────────┐
│                    │
│    oyun ekranı     │
│     480x432        │
│                    │
├────────────────────┤
│                    │
│ [SELECT]  [START]  │
│                    │
└────────────────────┘
```

- Görüntü kendi kodumuzda 90° döndürülerek çizilir (Android'in döndürmesine bırakılmaz).
- 3 kat büyütme: en yakın komşu.
- Select ve Start yerel kodla çizilen iki büyük düğme.
  - Dokunma basılı tuttukça basılı sayılır: parmak kalkınca bırakılır.
  - Dokunmatik ekran tek dokunuş algılasa da fiziksel tuşlarla aynı anda kullanılabilir.

### Tuşlar

- Yön tuşları dikey tutuşa göre döndürülür: dik tutuşta tekerin üstteki tuşu "yukarı".
- Fn = A, AEL = B. Basılı tuttukça basılı sayılır.
- Birden çok fiziksel tuş aynı anda basılı olabilir; tuş durumu ayrı ayrı izlenir.
- Teker: ses düzeyi.
- MENU: oyunu durdurur, menüyü açar.

### Menü

- Seçenekler: Devam, Durumu kaydet, Durumu yükle, Ekranı çevir, Oyun listesi, Çık.
- Oyun ekranının üstüne yerel kodla çizilir.
- Yön tuşlarıyla gezilir, Fn ile seçilir, MENU ile kapanır (Devam).
- Menüdeyken emülasyon ve ses durur, ses oturumu kapanır. "Devam" ile yeniden açılır.
- "Ekranı çevir" görüntüyü ve yön tuşlarını 180° döndürür (tutamak yukarıda tutanlar için). Seçim hatırlanır.

### Oyun listesi (dikey)

- Kartın `GBC` klasöründeki `.gb` ve `.gbc` dosyaları, ada göre sıralı.
- Yön tuşlarıyla gezilir, Fn ile başlatılır, MENU ile uygulamadan çıkılır.
- Son oynanan oyun listede seçili gelir.
- Klasör yoksa ya da boşsa: "Kartın GBC klasörüne .gb / .gbc dosyası koy" mesajı.
- Okunamayan ya da bozuk dosya: listede kalır, açılınca "Bu dosya açılamadı" mesajı, çökme olmaz.

## Kayıtlar

- **Pil kaydı:** `GBC/<oyun>.sav`. Oyun açılınca okunur. Menü açılınca, oyundan çıkınca ve `onPause`'da yazılır.
- **Durum kaydı:** `GBC/<oyun>.st0`, tek yuva.
- Yazma: önce `.tmp`, sonra yeniden adlandırma.
- Durum kaydının biçimi çekirdeğe özgü. Başlığında çekirdek adı ve sürümü bulunur; uymazsa yüklenmez ("Bu kayıt bu sürümle açılmıyor").
- Ayarlar (ses düzeyi, ekran yönü, son oyun) SharedPreferences'ta, birkaç yüz bayt.

## Ses

- `minigb_apu` örnekleri üretir. Örnekler 48 kHz'e çevrilip (gerekirse basit doğrusal ara değerleme) Sony ses yoluna verilir.
- Zamanlama sesten yönetilir: ses tamponu dolmaya yakınken emülasyon bekler, boşalmaya yakınken hızlanır. Böylece emülasyon 59,7 Hz'te kalır, ses kesilmez.
- Ses oturumu yalnızca oyun oynarken açık.

## Hız

- Hedef: emülasyon tam hızda, ekranda ~30 fps.
- Emülasyon, çizim ve ses ayrı iş parçacıklarında.
- İlk iş olarak kamerada, test ROM'uyla, ses ve çizim olmadan saniyede kaç kare emüle edildiği ölçülür. 60'ın altındaysa önce bu çözülür (derleme seçenekleri, çekirdeğin hız seçenekleri), sonra devam edilir.

## Testler

- **Bilgisayarda:**
  - çekirdek aynı arayüzle bilgisayar için de derlenir,
  - serbest lisanslı test ROM'ları çalıştırılır (ör. Blargg'ın `cpu_instrs`'i ve `cgb-acid2`/`dmg-acid2`),
  - çıktı görüntüleri bilinen sonuçla karşılaştırılır.
- **Kamerada:**
  - tuş kodu testi (Fn ve AEL'in uygulamaya ulaşıp ulaşmadığı),
  - hız ölçümü, ekran görüntüleri, ses,
  - kayıt/yükleme,
  - menüden çıkış ve uygulamadan çıkışta ses oturumunun kapanması.
- Ticari ROM indirilmez. Kullanıcının kendi oyunlarıyla denemeyi kullanıcı yapar.

## Proje

- Klasör: bu deponun kökü.
- Düzen Glowfly/CamTube'dan: `app/` (manifest, `src/`, `jni/`, `res/`, `build.sh`), `build-apk.sh`, `tools/`, `scripts/check-no-neon.sh`.
- Sony ses kodu CamTube'dan uyarlanır.
- Walnut-CGB ve minigb_apu belirli bir sürümle, lisans dosyalarıyla birlikte projeye konur. Telif bildirimleri korunur (Peanut-GB, SameBoy'dan gelen parçalar).
- GitHub'a yükleme bu işin parçası değil, sonra sorulur.

## Açık nokta

- Fn ve AEL tuşlarının uygulamaya ulaşıp ulaşmadığı. İlk adımda risksiz bir tuş kodu testiyle öğrenilir. Ulaşmazlarsa kullanıcıya C1 ya da deklanşör önerilir; bu kullanıcının kararı.

## Benim kararlarım (yazılırken netleşenler)

- **Ses düzeyi göstergesi:** Teker çevrilince ekranın altında ~1 sn bir ses düzeyi göstergesi.
- **Uygulama arka plana giderse** (`onPause`): oyun durur, pil kaydı yazılır, ses oturumu kapanır. Geri gelince menü açık gelir; oyun kendiliğinden devam etmez.
- **Renksiz (DMG) oyunlar:** gerçek bir GBC'deki gibi uyumluluk paletiyle oynatılır.
- **Yazılar:** Menü ve listedeki yazılar Türkçe karakterleri (ş, ğ, ı, İ, ö, ü, ç) doğru göstermeli. Bunun için Android ile bir bitmap'e çizilip yerel kodla ekrana kopyalanabilir. Yöntem geliştiricinin.
- **Saatli kartuşlar** (ör. MBC3 saati olan oyunlar): Walnut-CGB'nin desteklediği kadarıyla. Saat sapması kabul.

## Geliştiriciye kalanlar

- Menünün, listenin ve düğmelerin görünüşü ve yazı tipi (yerel çizim için küçük bir bitmap yazı tipi gerekir).
- Ses ara değerlemesinin ve tampon boyutlarının ayrıntısı.
- Walnut-CGB'nin hız seçeneklerinin hangilerinin açılacağı (ölçüme göre).
