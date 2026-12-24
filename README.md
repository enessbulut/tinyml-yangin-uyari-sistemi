<div align="center">

# 🔥 Orman Yangını Erken Uyarı Sistemi

**ESP32-S3 üzerinde çalışan yapay sinir ağı ile yangın riskini yerinde sınıflandıran, düşük maliyetli gömülü sistem**

![ESP32-S3](https://img.shields.io/badge/ESP32--S3-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![Arduino](https://img.shields.io/badge/Arduino-00878F?style=for-the-badge&logo=arduino&logoColor=white)
![Edge Impulse](https://img.shields.io/badge/Edge%20Impulse-3B47C2?style=for-the-badge)
![MQTT](https://img.shields.io/badge/MQTT-660066?style=for-the-badge&logo=mqtt&logoColor=white)
![Adafruit IO](https://img.shields.io/badge/Adafruit%20IO-000000?style=for-the-badge&logo=adafruit&logoColor=white)

| 🎯 Test doğruluğu | ⚡ Çıkarım süresi | 🧠 Model RAM | 💾 Model flash |
|:---:|:---:|:---:|:---:|
| **%98,12** | **6 ms** | **1,9 KB** | **49,4 KB** |

<img src="images/devre.jpg" alt="Kurulan devre" width="420">

</div>

## 📑 İçindekiler

- [Projenin amacı](#-projenin-amacı)
- [Öne çıkan özellikler](#-öne-çıkan-özellikler)
- [Sistem mimarisi](#%EF%B8%8F-sistem-mimarisi)
- [Donanım](#-donanım)
- [Sensör okuma ve sinyal işleme](#-sensör-okuma-ve-sinyal-işleme)
- [Yapay zekâ modeli](#-yapay-zekâ-modeli)
- [Gömülü yazılım](#-gömülü-yazılım)
- [Uzaktan izleme](#-uzaktan-izleme)
- [Sonuçlar](#-sonuçlar)
- [Kurulum](#-kurulum)
- [Karşılaşılan sorunlar ve çözümler](#-karşılaşılan-sorunlar-ve-çözümler)
- [Sınırlamalar ve gelecek çalışmalar](#-sınırlamalar-ve-gelecek-çalışmalar)

## 🎯 Projenin amacı

Yaz aylarında orman yangınlarının nerede ve ne zaman çıkacağı önceden bilinemiyor. Yangın ne kadar erken fark edilirse müdahale o kadar kolaylaşıyor. Bu projenin amacı, yangın riskini erken aşamada fark eden, düşük maliyetli bir sensör düğümü geliştirmektir.

Basit eşik değeri kullanan sistemlerde MQ serisi gaz sensörleri kolonya veya alkol buharına da tepki verdiği için sık sık yanlış alarm oluşur. Bu projede tek bir ölçüme bakmak yerine **son 40 saniyenin verisi** bir yapay sinir ağına verilir ve ortam üç sınıftan birine ayrılır:

| Durum | LED | Anlamı |
|---|:---:|---|
| Isınıyor | 🔵 | Sensörler çalışma sıcaklığına ulaşıyor, model henüz karar vermiyor |
| **Normal** | 🟢 | Risk yok |
| **Dikkat** | 🟡 | Hafif duman ya da sıcak ve kuru hava (sıcaklık ≥ 30 °C ve nem ≤ %30) |
| **Tehlike** | 🔴 | Yoğun duman (yaklaşık 300 ppm ve üzeri) |

## ✨ Öne çıkan özellikler

- 🧠 **Karar cihazda verilir.** Model ESP32-S3 üzerinde çalışır, internet kesilse de LED uyarmaya devam eder.
- 📏 **Her sensör kendi temiz havasına göre değerlendirilir.** Sensörler arasındaki farklar böylece azalır.
- 💾 **Elektrik kesintisine dayanıklıdır.** Temiz hava değeri kalıcı bellekte (NVS) saklanır.
- ⏱️ **Ölçümler `millis()` ile zamanlanır.** Ana döngü ölçüm aralarında `delay()` ile beklemez.
- ☁️ **Uzaktan izlenir.** Ölçümler ve karar MQTT ile Adafruit IO panosuna gönderilir.
- 🔄 **Uzaktan komut alır.** Panodaki düğmeyle temiz hava değeri sıfırlanabilir.

## 🏗️ Sistem mimarisi

```mermaid
flowchart LR
    subgraph S["Sensörler"]
        D["DHT11<br/>sıcaklık, nem"]
        M2["MQ-2<br/>duman"]
        M135["MQ-135<br/>hava kirliliği"]
    end
    subgraph E["ESP32-S3"]
        O["Özellik çıkarımı<br/>6 değer"]
        N["Yapay sinir ağı<br/>40 sn pencere"]
        K{"Karar"}
    end
    subgraph B["Adafruit IO"]
        Q["MQTT sunucusu"]
        P["Pano"]
    end
    D --> O
    M2 -->|gerilim bölücü| O
    M135 -->|gerilim bölücü| O
    O --> N --> K
    K --> L["RGB LED"]
    K -->|MQTT| Q --> P
    P -.->|taban_sifirla| K
```

## 🔧 Donanım

| Bileşen | Ölçtüğü büyüklük | Besleme | ESP32-S3 bağlantısı |
|---|---|:---:|---|
| DHT11 | Sıcaklık, bağıl nem | 3,3 V | GPIO4 |
| MQ-2 | Duman ve yanıcı gazlar | 5 V | AO → gerilim bölücü → GPIO5 |
| MQ-135 | Hava kirliliği (CO, alkol, amonyak vb.) | 5 V | AO → gerilim bölücü → GPIO6 |
| 6 adet 10 kΩ direnç | Her MQ sensörü için 3 adet | – | – |

### Gerilim bölücü

MQ modüllerinin analog çıkışı 5 V'a kadar çıkabilir, ESP32-S3'ün analog girişleri ise 3,3 V'u aşmamalıdır. Bu yüzden her sensörün çıkışına gerilimi 2/3'üne düşüren bir bölücü eklendi:

```text
AO ──[ 10 kΩ ]──┬──[ 10 kΩ ]──[ 10 kΩ ]── GND
                │
              GPIO
```

Yazılımda okunan değer **1,5 ile çarpılarak** sensörün gerçek çıkış gerilimi bulunur.

> [!WARNING]
> MQ modüllerinin AO çıkışını gerilim bölücü olmadan ESP32'ye bağlamayın, kart zarar görebilir.

## 📡 Sensör okuma ve sinyal işleme

Sensörler **2 saniyede bir** okunur. Analog okuma, fabrika kalibrasyonunu kullanan `analogReadMilliVolts()` ile yapılır ve gürültüyü azaltmak için **16 okumanın ortalaması** alınır.

### Modele verilen 6 değer

| # | Değer | Hesap |
|:---:|---|---|
| 1 | Sıcaklık | `(T − 25) / 10` |
| 2 | Nem | `(H − 60) / 25` |
| 3 | MQ-2 gerilimi | `V2 − 0,30` |
| 4 | MQ-135 gerilimi | `V135 − 0,30` |
| 5 | MQ-2 oranı | `log10(V2 / taban2) / 0,5` |
| 6 | MQ-135 oranı | `log10(V135 / taban135) / 0,5` |

### Taban (temiz hava) değeri

Aynı model iki MQ sensörü bile temiz havada farklı gerilim verir. Bu nedenle ölçüm, sensörün kendi temiz hava değerine (**taban**) bölünür. Tabanın bozulmaması için şu kurallar uygulanır:

- **Hatalı ölçüm filtresi:** 0,02 V altındaki okumalar gevşek kablo sayılır, yerine son geçerli değer kullanılır.
- **Isınma:** Açılıştan sonra 3–6 dakika beklenir, bu sürede karar verilmez.
- **Yalnızca sakin ölçümler:** Taban, kendisinin 1,3 katından düşük ölçümlerle güncellenir. Duman başlayınca taban dumanı temiz hava sanmaz.
- **Yüzdelik hesap:** Taban en küçük değer yerine son 300 sakin ölçümün %5'lik yüzdeliğidir. Birkaç hatalı okuma onu bozamaz.
- **Kalıcı bellek:** Flash ömrünü korumak için ilk kayıttan sonra en fazla saatte bir ve yalnızca son 30 dakika Normal geçtiyse yazılır.

## 🧠 Yapay zekâ modeli

Model **Edge Impulse** üzerinde eğitildi ve Arduino kütüphanesi olarak ESP32-S3'e yüklendi.

```mermaid
flowchart LR
    A["Girdi<br/>20 ölçüm × 6 değer = 120"] --> B["Dense 64"] --> C["Dropout 0,1"] --> D["Dense 32"] --> E["Softmax<br/>Normal / Dikkat / Tehlike"]
```

| Parametre | Değer |
|---|---|
| Pencere / kaydırma | 40 s / 10 s |
| Eğitim turu | 100 |
| Öğrenme oranı | 0,0005 |
| Eğitim penceresi | 55.084 (Normal 41.588, Dikkat 7.089, Tehlike 6.407) |
| Kullanılan sürüm | float32 |

<table>
<tr>
<td width="50%" align="center"><img src="images/ornek_kayit.png" alt="Örnek kayıt"><br><sub><b>Tehlike etiketli bir kaydın altı değeri</b></sub></td>
<td width="50%" align="center"><img src="images/ozellik_uzayi.png" alt="Özellik uzayı"><br><sub><b>Sınıfların özellik uzayındaki dağılımı</b></sub></td>
</tr>
</table>

> [!NOTE]
> Eğitim ve test verisi gerçek bir yangından toplanmadı. Sensörlerin datasheet eğrileri ve bu devrede ölçülen temiz hava gerilimleri kullanılarak bilgisayar ortamında hazırlandı.

## 💻 Gömülü yazılım

```mermaid
flowchart TD
    A["setup()<br/>NVS'den tabanı oku, WiFi ve MQTT'yi hazırla"] --> B["Bağlantıyı koru<br/>gelen komutları işle"]
    B --> C{"2 saniye<br/>doldu mu?"}
    C -->|Hayır| B
    C -->|Evet| D["Sensörleri oku"]
    D --> E["Filtrele, tabanı güncelle,<br/>6 değeri hesapla"]
    E --> F{"Pencere dolu ve<br/>10 saniye geçti mi?"}
    F -->|Evet| G["Modeli çalıştır,<br/>kararı güncelle"]
    F -->|Hayır| H["Adafruit IO'ya gönder,<br/>LED'i güncelle"]
    G --> H
    H --> B
```

| Görev | Periyot |
|---|---|
| Bağlantı kontrolü, komut dinleme | Her döngü |
| Sensör ölçümü | 2 saniye |
| Model çalıştırma | 10 saniye |
| Buluta gönderim | 15 saniye, durum değişince hemen |
| Tabanı NVS'ye yazma | İlk kayıttan sonra en fazla saatte bir |

**Karar yumuşatma:** Tehlike kararı beklemeden gösterilir. Normal'den Dikkat'e geçiş ve daha düşük seviyeye iniş için art arda iki uyumlu sonuç gerekir. Böylece tek bir kararsız ölçüm uyarıyı değiştirmez.

**Derleme kontrolü:** Modelin beklediği girdi sayısı `static_assert` ile denetlenir. Farklı pencere ayarına sahip bir model eklenirse kod derlenmez.

## 📊 Uzaktan izleme

Cihaz, **MQTT** protokolüyle Adafruit IO'ya bağlanır. Üç lamba risk durumunu, göstergeler anlık değerleri gösterir.

<div align="center">
<img src="images/pano.png" alt="Adafruit IO panosu" width="800">
<br><sub><b>Bir deneme sırasında panonun görünümü</b></sub>
<br><br>
<img src="images/pano_grafik.png" alt="Pano grafikleri ve komut düğmesi" width="800">
<br><sub><b>Zaman grafikleri ve tabanı sıfırlayan komut düğmesi (cihaz veri göndermezken)</b></sub>
</div>

| Feed | Yön | İçerik |
|---|:---:|---|
| `sicaklik` | ⬆️ | Sıcaklık (°C) |
| `nem` | ⬆️ | Bağıl nem (%) |
| `mq2` | ⬆️ | Tahmini duman (ppm) |
| `mq135` | ⬆️ | Tahmini hava kirliliği (CO eşdeğeri, ppm) |
| `durum` | ⬆️ | Isınıyor / Normal / Dikkat / Tehlike |
| `risk` | ⬆️ | -1 / 0 / 1 / 2 |
| `komut` | ⬇️ | `taban_sifirla` tabanı siler ve cihazı yeniden başlatır |

> ppm değerleri tahminidir. Sensörler kalibre edilmediği için yalnızca fikir verir ve modelin kararında kullanılmaz.

## 📈 Sonuçlar

### Test başarısı

<div align="center">
<img src="images/model_testi.png" alt="Edge Impulse model testi" width="650">
</div>

| Gerçek ＼ Tahmin | Normal | Dikkat | Tehlike | F1 |
|---|:---:|:---:|:---:|:---:|
| **Normal** | **%98,1** | %1,9 | %0,0 | 0,99 |
| **Dikkat** | %0,6 | **%98,7** | %0,6 | 0,94 |
| **Tehlike** | %0,0 | %2,8 | **%97,2** | 0,98 |

✅ Test kümesinde **hiçbir Tehlike penceresi Normal olarak sınıflandırılmadı.** Bir erken uyarı sistemi için en kritik hata budur.

### Cihaz üzerindeki performans

<div align="center">
<img src="images/dagitim.png" alt="int8 ve float32 karşılaştırması" width="700">
<br><sub><b>Edge Impulse'ın ESP32 (240 MHz) için tahminleri</b></sub>
</div>

| Sürüm | Süre | RAM | Flash | Doğruluk |
|---|:---:|:---:|:---:|:---:|
| **float32 (kullanılan)** | 6 ms | 1,9 KB | 49,4 KB | **%98,12** |
| int8 | 2 ms | 1,5 KB | 24,0 KB | %97,75 |

WiFi, MQTT ve model birlikte derlendiğinde program belleğinin **%79'u**, dinamik belleğin **%17'si** kullanılır.

### Gerçek cihaz denemesi

Temiz havada cihaz Normal kararı verdi. Sensörlere duman verildiğinde Dikkat ve Tehlike uyarıları hem LED'de hem de panoda görüldü.

## 🚀 Kurulum

**1. Arduino IDE'yi hazırlayın**
- Kart yöneticisinden **esp32 (Espressif Systems)** paketini kurun. Proje 4.0.0 sürümüyle derlendi.
- Kütüphane yöneticisinden **DHT sensor library** (Adafruit) ve **PubSubClient** kütüphanelerini kurun.

**2. Modeli ekleyin**
- Bu repodaki `ei-enes61-project-1-arduino-1.0.1-impulse-1.zip` dosyasını indirin.
- **Sketch → Include Library → Add .ZIP Library** ile seçin. Bu kütüphane olmadan kod derlenmez.

**3. Adafruit IO'yu hazırlayın**
- Ücretsiz hesap açın ve şu feed'leri oluşturun: `sicaklik`, `nem`, `mq2`, `mq135`, `durum`, `risk`, `komut`

**4. Bilgilerinizi yazın**

`orman_yangini/orman_yangini.ino` içindeki şu satırları doldurun:

```cpp
const char* WIFI_ADI   = "WIFI_ADINIZ";
const char* WIFI_SIFRE = "WIFI_SIFRENIZ";
const char*    AIO_KULLANICI = "ADAFRUIT_KULLANICI_ADINIZ";
const char*    AIO_ANAHTAR   = "ADAFRUIT_ANAHTARINIZ";
```

**5. Yükleyin ve çalıştırın**
- Kodu karta yükleyin, seri monitörü **115200** baud ile açın.
- İlk açılışı **temiz havada** yapın. İlk karar yaklaşık 4 dakika sonra gelir.

> [!CAUTION]
> WiFi şifrenizi ve Adafruit anahtarınızı GitHub'a yüklemeyin.

### 📁 Klasör yapısı

```text
├── README.md
├── ei-enes61-project-1-arduino-1.0.1-impulse-1.zip   # Edge Impulse modeli
├── orman_yangini/
│   └── orman_yangini.ino                             # ESP32-S3 kodu
└── images/                                           # Görseller
```

## 🛠 Karşılaşılan sorunlar ve çözümler

| Sorun | Çözüm |
|---|---|
| Bilgisayar ve ESP32 farklı ağlarda olduğu için veri yerel sunucuya ulaşmadı | İnternet üzerindeki bir MQTT sunucusuna geçildi |
| 220 Ω'luk bölücü sensör çıkışını olduğundan düşük gösterdi | 10 kΩ dirençlere geçildi |
| Gevşek kablolar ani 0 V okumalarına ve yanlış uyarıya yol açtı | Hatalı ölçüm filtresi ve yüzdelik taban eklendi |
| Sensöre nefes verilince yanlış uyarı oluştu | Eğitim verisine nefes durumları eklendi |

## 🔭 Sınırlamalar ve gelecek çalışmalar

**Sınırlamalar**
- Model gerçek yangın verisiyle eğitilmedi, sahadaki başarı test sonucundan düşük olabilir.
- MQ sensörleri kalibre edilmedi. Kolonya gibi alkol buharları kısa süreli Dikkat uyarısı verebilir.
- DHT11'in ölçüm aralığı 0–50 °C'dir, daha yüksek sıcaklıklar güvenilir değildir.
- MQTT bağlantısı şifresizdir (port 1883).

**Gelecek çalışmalar**
- [ ] Gerçek sensör kayıtlarıyla modeli yeniden eğitmek
- [ ] Rüzgâr sensörü eklemek
- [ ] Orman koşulları için LoRa ve güneş enerjisi kullanmak
- [ ] TLS ile şifreli MQTT bağlantısına (port 8883) geçmek

> [!IMPORTANT]
> Bu proje eğitim amaçlıdır, sertifikalı bir yangın alarm sistemi yerine kullanılmamalıdır.

---

<div align="center">

**Enes Bulut** · Gömülü Sistemler dersi projesi · 2026

</div>
