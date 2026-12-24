//MQ-2 => duman ve yanıcı gazları algılamak için kullanılan sensördür.
//MQ-135=> hava kalitesi sensörüdür. karbonmonoksit,alkol buharı, amonyak gibi birçok gaza tepki verir.
//Havadaki yanıcı gaz miktarları arttıça bu sensörlerin çıkış gerilimleri artar
//bu sensörlerin doğru ölçüm yapabilmesi için bir mikatar ısınması gerekmektedir
//bu sensörlerden gelen verileri değerlendirebilmek için öncelikle normal şartlar altında yani havada yanıcı gaz miktarı min durumda iken ölçüm gerçekleştirdik
// bu sayede sensörlerden gelen diğre verileri belirlenen bu taban değerlerine göre değerlendirdik.
//modele MQ değerlerini verirken voltaj/taban şeklinde veriyoruz. bu şekilde yapmamızın sebebi her sensörün aynı ortamda aynı şartlar altında voltaj değerleri aynı değildir,
// ama aynı değişkenlikte oranları aynıdır bu yüzden modeli sadece bu projede kullanılan sensörler bazında değil genel amaçlı bir şekilde eğitmek için oran kullanıldı.
//esp her 2 sn de bir ölçüm gerçekleştiriyor.ölçümde hesaplanan değerler:  
            //Sıcaklık
           //Nem
          //MQ-2 voltajı
         //MQ-135 voltajı
        //MQ-2 oranı (voltaj ÷ taban)
       //MQ-135 oranı (voltaj ÷ taban)
//geliştirilen model tek bir ölçüme bakarak karar vermiyor. son 40 sn deki ölçümlere bakarak karar veriyor.
//esp de her 2 sn de bir ölçüm alındığı için 40 sn de toplam 20 ölçüm alınıyor her ölçümde 6 değer oldduğundan toplam 120 değere bakıp karar veriyor
//window size = 40 sn = 40000ms , window increase = 10000ms



#include <Enes61-project-1_inferencing.h> //edge impluse da geliştirdiğimiz modelin kütüphanesi 
#include <DHT.h>           // DHT11'in kutuphanesi
#include <WiFi.h>          // ESP32'yi bir WiFi agina baglamak icin
#include <PubSubClient.h>  // MQTT kütüphanesidir.
#include <Preferences.h>   // NVS: elektrik kesilince silinmeyen kucuk hafiza yi kullanmak için
#include <algorithm>       // diziler üzerinde işlemler yapmak için


//static_assert(koşul, "koşul yanlışsa gösterilecek mesaj")
//bu komut esp kodunun modele verdiği veri sayısının modelin beklediği veri sayısı ile aynı olup olmadığına bakar aynı değilse kod derlenmez ve esp ye yüklenmez
static_assert(EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE == 120,
              "Model 120 girdi bekliyor olmali (20 olcum x 6 eksen). Edge Impulse pencere ayarini kontrol et.");

//burda gpıo pinlerini tanımlıyoruz.
#define DHTPIN    4
#define DHTTYPE   DHT11 //HT kütüphanesi DHT22 gibi başka modelleri de desteklediği için hangisini kullandığımızı söylüyoruz.
#define MQ2_PIN   5
#define MQ135_PIN 6

//dirençlerin düşürdüğü voltajı eski haline getirmek için tanımladık.
#define BOLUCU_CARPANI 1.5

//sensorlerin bulunduğu ortam hiçdeğişmese bile sensörlerin yaptığı ölçümler her seferinde az farklarla değişiyor bu yüzden sensörlerden gelen verileri 16 kez okunup ortalaması alınmaktadır
#define ADC_ORNEK_SAYISI 16


const char* WIFI_ADI   = "WIFI_ADINIZ";
const char* WIFI_SIFRE = "WIFI_SIFRENIZ";


const char*    AIO_KULLANICI = "ADAFRUIT_KULLANICI_ADINIZ"; //Adafruit IO kullanıcı adı
const char*    AIO_ANAHTAR   = "ADAFRUIT_ANAHTARINIZ"; //Adafruit IO anahtarı
const char*    MQTT_SUNUCU   = "io.adafruit.com"; //mqtt broker ın adresi verilerin gittiği uzak sunucunun adresidir
const uint16_t MQTT_PORT     = 1883; // sunucuya ait esp nin bağlandığı portu


const char* FEED_SICAKLIK = "sicaklik";
const char* FEED_NEM      = "nem";
const char* FEED_MQ2      = "mq2";     
const char* FEED_MQ135    = "mq135";   
const char* FEED_DURUM    = "durum";   
const char* FEED_RISK     = "risk";   
const char* FEED_KOMUT    = "komut";   


const uint32_t ADAFRUIT_ARALIK_MS = 15000; //esp 15 snde bir veri gönderecek
const int      DAKIKA_LIMIT       = 26;   //espnin göndereceği 1 dk da 26 veriyi geçmeyecek

const uint32_t ORNEK_MS = 2000;                 // 2 sn'de bir olcum
const int   PENCERE = 20, ADIM = 5, EKSEN = 6;  // 40 sn pencere, 10 sn'de bir cikarim, 6 eksen
const float HATALI_V = 0.02f;                   // bunun altindaki MQ degeri = gevsek kablo
const int   ISINMA_MIN = 90, ISINMA_MAKS = 180, YARIM = 15;  // isinma 3-6 dk
const float DUSUS_ORANI = 0.95f;
const float SAKIN = 1.30f, NVS_DUSUK = 0.80f, SUPHELI = 1.30f;
const int   TAMPON = 300, MIN_SAKIN = 30;
const float KARARLILIK = 1.06f, KABUL_UST = 2.00f;   
const float SURUNME = 1.0000271f;                     // saatte en fazla %5 yukari surunme
const float UST[2] = {0.40f, 0.50f};                  // 10k bolucu: NVS bosken taban ust siniri

DHT dht(DHTPIN, DHTTYPE); //dht nesnesi oluşturduk
WiFiClient   wifiIstemci;          // TCP baglantisini kuran,internetteki sunucuyla bağlantı kuran nesne
PubSubClient mqtt(wifiIstemci);    // MQTT ile iletişim kuran nesnedir.mqtt mesajlarını (verileri) göndermek için wifiİstemcının kurduğu tcp bağlantısını kullanıyor.
Preferences  nvs;                  // kalici hafizayi kulanmak için oluşturulan nesne




float yuzdelik5(const float* a, int n) {
  static float kopya[TAMPON];
  memcpy(kopya, a, n * sizeof(float));
  int k = (n - 1) * 5 / 100;                       // tamsayi bolmesi: n=300 -> 14, n=30 -> 1
  std::nth_element(kopya, kopya + k, kopya + n);   // k'inci en kucugu yerine koyar (tam siralamadan hizli)
  return kopya[k];
}


struct Sensor {
  float son_gecerli = NAN;                   // son gecerli (0V olmayan) olcum
  float isinma[2 * YARIM]; int isinma_say = 0;   // isinmadaki son 30 deger
  float B = NAN;                             // temel cizgi (temiz hava degeri)
  bool  supheli = false;                     // acilista duman suphesi
  float tampon[TAMPON]; int t_say = 0, t_yaz = 0;   // SADECE sakin olcumler (uzun yangin sorununun cozumu)
  float son[TAMPON];                         // son 300 olcumun hepsi 
  bool  kabul_izni = true;

  
  float filtre(float v) {
    if (isnan(v) || v < HATALI_V) return isnan(son_gecerli) ? HATALI_V : son_gecerli;
    son_gecerli = v; return v;
  }
 
  void isinmaya_ekle(float v) {
    if (isinma_say < 2 * YARIM) isinma[isinma_say++] = v;
    else { memmove(isinma, isinma + 1, (2 * YARIM - 1) * sizeof(float)); isinma[2 * YARIM - 1] = v; }
  }
  bool dusuyor() {
    if (isinma_say < 2 * YARIM) return true;
    float o = 0, s = 0;
    for (int i = 0; i < YARIM; i++) { o += isinma[i]; s += isinma[YARIM + i]; }
    return (s / YARIM) < DUSUS_ORANI * (o / YARIM);
  }
  void taban_baslat(bool nvs_var, float B_nvs, float ust) {
    float M = yuzdelik5(isinma, isinma_say);
    if (!nvs_var) { B = fminf(M, ust); kabul_izni = M < SUPHELI * ust; return; }
    float r = M / fmaxf(B_nvs, 0.01f);
    if (r < NVS_DUSUK) B = M;                          // kayitli taban eskimis: asagi cek (guvenli yon)
    else { B = B_nvs; supheli = (r > SUPHELI); }       // yuksekse tabani YUKSELTME (duman olabilir)
  }
  void guncelle(float v) {
    if (v < SAKIN * B) {
      tampon[t_yaz] = v; t_yaz = (t_yaz + 1) % TAMPON; if (t_say < TAMPON) t_say++;
      if (t_say >= MIN_SAKIN) B = yuzdelik5(tampon, t_say);
      if (t_say >= TAMPON) supheli = false;
    } else {
      B *= SURUNME;
    }
  }
  bool kararli_mi(float& o) {
    float enk = 1e9f, enb = 0, top = 0;
    for (int b = 0; b < 5; b++) {
      float t = 0;
      for (int i = 0; i < 60; i++) t += son[b * 60 + i];
      t /= 60; enk = fminf(enk, t); enb = fmaxf(enb, t); top += t;
    }
    o = (top / 5) / fmaxf(B, 0.01f);
    return enb <= KARARLILIK * enk && o < KABUL_UST;
  }
  void kabul_et() {
    memcpy(tampon, son, sizeof(son)); t_say = TAMPON; t_yaz = 0;
    B = yuzdelik5(tampon, TAMPON); supheli = false;
  }
  float oran(float v) { return v / fmaxf(B, 0.01f); }
};

Sensor mq[2];                                   // mq[0] = MQ-2, mq[1] = MQ-135
float son_T = 25.0f, son_H = 60.0f;             // DHT okunamazsa kullanilacak son degerler
bool  nvs_var = false; float B_nvs[2] = {0, 0}; // NVS'teki kayitli tabanlar
bool  ilk_acilis = true;                        // acilista NVS bos muydu
int   n = 0; bool hazir = false; int hazir_say = 0;
float pencere[PENCERE][EKSEN]; int p_yaz = 0;   // son 20 olcumun eksenleri (halka tampon)
float features[PENCERE * EKSEN];                // modele verilen 120 sayi
float son_eksen[EKSEN];                         // MQTT'ye tani icin gonderilir
bool  eksen_var = false;

float logoran(float o) { o = fminf(fmaxf(o, 0.1f), 100.0f); return log10f(o) / 0.5f; }


enum { NORMAL = 0, DIKKAT = 1, TEHLIKE = 2 };
const char* SINIF_ADI[3] = {"Normal", "Dikkat", "Tehlike"};

int   ham_karar   = -1;             // modelin son cikarimdaki sonucu
int   onceki_ham  = -1;             // bir onceki cikarimin sonucu
int   ekran_karar = -1;             // yumusatilmis karar (panoda ve LED'de gorunen)
float olasilik[3] = {NAN, NAN, NAN};

unsigned long hazir_ms = 0;            // ilk cikarimin yapildigi an
unsigned long son_normal_disi_ms = 0;  // en son Normal disi karar / supheli durum
bool normal_disi_goruldu = false;



void karar_yumusat(int yeni) {
  if (ekran_karar < 0) {
    ekran_karar = yeni;                                         // ilk sonuc
  } else if (yeni == TEHLIKE) {
    ekran_karar = TEHLIKE;
  } else if (yeni > ekran_karar) {                              // Normal -> Dikkat
    if (onceki_ham >= DIKKAT) ekran_karar = yeni;
  } else if (yeni < ekran_karar) {                              // asagi inis
    if (onceki_ham >= 0 && onceki_ham < ekran_karar) ekran_karar = max(onceki_ham, yeni);
  }
  onceki_ham = yeni;
}

void cikarim_yap() {
  for (int i = 0; i < PENCERE; i++)
    memcpy(&features[i * EKSEN], pencere[(p_yaz + i) % PENCERE], EKSEN * sizeof(float));

  signal_t sinyal;
  numpy::signal_from_buffer(features, PENCERE * EKSEN, &sinyal);
  ei_impulse_result_t sonuc = {0};
  EI_IMPULSE_ERROR hata = run_classifier(&sinyal, &sonuc, false);
  if (hata != EI_IMPULSE_OK) {
    Serial.print("!! Model calistirilamadi, hata kodu: ");
    Serial.println((int)hata);
    return;
  }

  
  for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
    const char* ad = sonuc.classification[i].label;
    float p = sonuc.classification[i].value;
    if (strcmp(ad, "Normal") == 0)  olasilik[NORMAL]  = p;
    if (strcmp(ad, "Dikkat") == 0)  olasilik[DIKKAT]  = p;
    if (strcmp(ad, "Tehlike") == 0) olasilik[TEHLIKE] = p;
  }
  ham_karar = NORMAL;
  for (int c = 1; c < 3; c++) if (olasilik[c] > olasilik[ham_karar]) ham_karar = c;

  karar_yumusat(ham_karar);
  if (hazir_ms == 0) { hazir_ms = millis(); son_normal_disi_ms = millis(); }
  if (ham_karar != NORMAL || ekran_karar != NORMAL) {
    son_normal_disi_ms = millis(); normal_disi_goruldu = true;
  }

  Serial.printf(">> MODEL: %s (ham: %s)  N=%.2f D=%.2f T=%.2f  [%d ms]\n",
                SINIF_ADI[ekran_karar], SINIF_ADI[ham_karar],
                olasilik[NORMAL], olasilik[DIKKAT], olasilik[TEHLIKE],
                (int)(sonuc.timing.dsp + sonuc.timing.classification));
}


unsigned long son_nvs_yazma_ms = 0;
bool bu_acilista_yazildi = false;

void nvs_yazma_kontrolu() {
  if (mq[0].t_say < TAMPON || mq[1].t_say < TAMPON) return;   
  if (mq[0].supheli || mq[1].supheli) return;                

  bool ilk_yazma = ilk_acilis && !bu_acilista_yazildi;
  if (ilk_yazma) {
    if (normal_disi_goruldu) return;                          // ilk kayitta hic alarm olmamali
  } else {
    if (millis() - son_nvs_yazma_ms < 60UL * 60 * 1000) return;     // en az 60 dk arayla
    if (millis() - son_normal_disi_ms < 30UL * 60 * 1000) return;   // son 30 dk hep Normal
    bool fark = fabsf(mq[0].B - B_nvs[0]) > 0.02f * B_nvs[0] ||
                fabsf(mq[1].B - B_nvs[1]) > 0.02f * B_nvs[1];       // en az %2 degismis olmali
    if (!fark) return;
  }

  nvs.putFloat("taban_mq2",   mq[0].B);
  nvs.putFloat("taban_mq135", mq[1].B);
  B_nvs[0] = mq[0].B; B_nvs[1] = mq[1].B; nvs_var = true;
  son_nvs_yazma_ms = millis(); bu_acilista_yazildi = true;
  Serial.printf("** NVS'e taban yazildi: MQ-2 %.3f V, MQ-135 %.3f V\n", B_nvs[0], B_nvs[1]);
}

bool olcum_isle(float T, float H, float V2, float V135) {
  n++;
  if (!isnan(T)) son_T = T; T = son_T;
  if (!isnan(H)) son_H = H; H = son_H;
  float v[2] = { mq[0].filtre(V2), mq[1].filtre(V135) };

  if (!hazir) {                                                // ISINMA
    mq[0].isinmaya_ekle(v[0]); mq[1].isinmaya_ekle(v[1]);
    bool kararli = !mq[0].dusuyor() && !mq[1].dusuyor();
    if (n >= ISINMA_MIN && (kararli || n >= ISINMA_MAKS)) {
      for (int j = 0; j < 2; j++) mq[j].taban_baslat(nvs_var, B_nvs[j], UST[j]);
      hazir = true;
      Serial.printf("** Isinma bitti (%d olcum). Taban: MQ-2 %.3f V, MQ-135 %.3f V%s\n",
                    n, mq[0].B, mq[1].B, (mq[0].supheli || mq[1].supheli) ? "  (DUMAN SUPHESI)" : "");
    } else {
      return false;
    }
  }

  mq[0].guncelle(v[0]); mq[1].guncelle(v[1]);
  for (int j = 0; j < 2; j++) mq[j].son[hazir_say % TAMPON] = v[j];
  int k = hazir_say + 1;
  if (k >= TAMPON && k % 60 == 0 && mq[0].kabul_izni && mq[1].kabul_izni) {   // bolum 7.1
    float o[2];
    bool k0 = mq[0].kararli_mi(o[0]), k1 = mq[1].kararli_mi(o[1]);
    if (k0 && k1) for (int j = 0; j < 2; j++) if (o[j] > SAKIN) {
      mq[j].kabul_et();
      Serial.printf("** Kararli yukseklik kabul edildi (sensor %d), yeni taban %.3f V\n", j, mq[j].B);
    }
  }

  
  float o2 = mq[0].oran(v[0]), o135 = mq[1].oran(v[1]);
  float e[EKSEN] = { (T - 25.0f) / 10.0f, (H - 60.0f) / 25.0f,
                     (v[0] - 0.30f) / 1.0f, (v[1] - 0.30f) / 1.0f,
                     logoran(o2), logoran(o135) };
  memcpy(pencere[p_yaz], e, sizeof(e)); p_yaz = (p_yaz + 1) % PENCERE;
  memcpy(son_eksen, e, sizeof(e)); eksen_var = true;
  hazir_say++;

  if (hazir_say < PENCERE) return false;                       // pencere henuz dolmadi
  if ((hazir_say - PENCERE) % ADIM == 0) {                     // her 5 olcumde bir (10 sn)
    cikarim_yap();
    nvs_yazma_kontrolu();
  }
  return true;
}


float aoVoltajiOku(int pin) {
  long toplam = 0;
  for (int i = 0; i < ADC_ORNEK_SAYISI; i++) toplam += analogReadMilliVolts(pin);
  return (toplam / (float)ADC_ORNEK_SAYISI / 1000.0f) * BOLUCU_CARPANI;
}


void wifiBaglan() {
  Serial.print("WiFi'ye baglaniliyor: ");
  Serial.println(WIFI_ADI);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();          // onceki baglanma denemesini durdur
  delay(100);
  WiFi.begin(WIFI_ADI, WIFI_SIFRE);

  unsigned long baslangic = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - baslangic < 15000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi baglandi ESP32'nin IP adresi: ");
    Serial.println(WiFi.localIP());
  } else {
    wl_status_t durum = WiFi.status();
    Serial.print("WiFi'ye baglanilamadi. Durum kodu: ");
    Serial.print(durum);
    if (durum == WL_NO_SSID_AVAIL)       Serial.println("  Bu isimde bir ag bulunamadi (ad yanlis ya da ag 5 GHz).");
    else if (durum == WL_CONNECT_FAILED) Serial.println("  Ag bulundu ama baglanilamadi, sifreyi kontrol et.");
    else                                 Serial.println("  Zaman asimi. Arka planda denemeye devam edilecek.");
  }
}

// Adafruit IO panosundaki dugmeden "taban_sifirla" komutu gelirse: NVS'teki tabanlari sil ve yeniden basla.

void mqttMesajGeldi(char* konu, byte* veri, unsigned int uzunluk) {
  String mesaj;
  for (unsigned int i = 0; i < uzunluk; i++) mesaj += (char)veri[i];
  String k = konu;
  if (k.endsWith("/throttle") || k.endsWith("/errors")) {    // Adafruit IO uyarisi
    Serial.print("!! Adafruit IO: ");
    Serial.println(mesaj);
    return;
  }
  Serial.print("MQTT komutu geldi: ");
  Serial.println(mesaj);
  if (mesaj == "taban_sifirla") {
    nvs.remove("taban_mq2");
    nvs.remove("taban_mq135");
    Serial.println("** NVS tabanlari silindi, yeniden baslatiliyor...");
    delay(500);
    ESP.restart();
  }
}

// loop() her turda cagirir. Olcum zamanlamasini bozmamak icin uzun sure BEKLEMEZ:
// baglanti yoksa birkac saniyede bir yeniden dener, o kadar.
unsigned long son_wifi_deneme = 0, son_mqtt_deneme = 0;

void baglantiyiKoru() {
  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - son_wifi_deneme > 10000) {
      son_wifi_deneme = millis();
      Serial.println("WiFi yok, yeniden deneniyor...");
      WiFi.disconnect();
      WiFi.begin(WIFI_ADI, WIFI_SIFRE);
    }
    return;
  }
  if (!mqtt.connected() && millis() - son_mqtt_deneme > 5000) {
    son_mqtt_deneme = millis();
    
    String istemciAdi = "esp32-enes-" + String((uint32_t)ESP.getEfuseMac(), HEX);
    Serial.print("Adafruit IO'ya baglaniliyor... ");
   
    if (mqtt.connect(istemciAdi.c_str(), AIO_KULLANICI, AIO_ANAHTAR)) {
      Serial.println("baglandi");
      char konu[96];
      snprintf(konu, sizeof(konu), "%s/feeds/%s", AIO_KULLANICI, FEED_KOMUT);
      mqtt.subscribe(konu);                         // panodaki dugmeden gelen komutlar
      snprintf(konu, sizeof(konu), "%s/throttle", AIO_KULLANICI);
      mqtt.subscribe(konu);                         // "cok hizli gonderiyorsun" uyarilari
      snprintf(konu, sizeof(konu), "%s/errors", AIO_KULLANICI);
      mqtt.subscribe(konu);                         // Adafruit IO'nun hata mesajlari
    } else {
      // -2: sunucuya ulasilamadi, 4: kullanici adi/anahtar yanlis, 5: yetki yok
      Serial.print("olmadi, kod = ");
      Serial.print(mqtt.state());
      if (mqtt.state() == 4 || mqtt.state() == 5) Serial.print("  (AIO kullanici adi / anahtari kontrol et)");
      Serial.println();
    }
  }
}


unsigned long dakika_bas = 0;
int dakika_sayac = 0;
unsigned long son_adafruit_ms = 0;
char son_gonderilen_durum[16] = "";

bool butceVar(int adet) {
  if (millis() - dakika_bas >= 60000) { dakika_bas = millis(); dakika_sayac = 0; }
  return dakika_sayac + adet <= DAKIKA_LIMIT;
}


void yayinla(const char* feed, const char* deger) {
  char konu[96];
  snprintf(konu, sizeof(konu), "%s/feeds/%s", AIO_KULLANICI, feed);
  if (mqtt.publish(konu, deger)) dakika_sayac++;
  else { Serial.print("!! Gonderilemedi: "); Serial.println(feed); }
}


// AO = 5 * RL / (Rs + RL)  ->  Rs = RL * (5/AO - 1)
// Olculen Rs'yi temiz havadaki Rs'ye (temel cizgi B) bolunce RL sadelesir:
//   k = Rs / Rs_hava = (5/V - 1) / (5/B - 1)
// Rs/R0 = k * (temiz hava orani). Datasheet egrisinden ppm'e ceviriyoruz.
// Kalibrasyon yapilmadigi icin bu bir TAHMIN'dir; buyuklugu dogru, kesin degil.
const float MQ2_HAVA = 9.83f, MQ135_HAVA = 3.58f;    // datasheet: temiz havada Rs/R0

float rsOrani(float V, float B) {                    // k = Rs / Rs_hava
  return (5.0f / V - 1.0f) / (5.0f / B - 1.0f);
}

// MQ-2 duman egrisi: log10(Rs/R0) = 0.53 - 0.44 * (log10(ppm) - log10(200))
float mq2Ppm(float V, float B) {
  if (isnan(B) || V < HATALI_V) return NAN;         
  float r = rsOrani(V, B) * MQ2_HAVA;
  if (r >= MQ2_HAVA) return 0;                        // temiz hava ya da daha temiz
  return fminf(powf(10.0f, log10f(200.0f) + (0.53f - log10f(r)) / 0.44f), 10000.0f);
}

// MQ-135 CO egrisi: (10 ppm, 2.835) ile (200 ppm, 1.346) noktalarindan gecen dogru
float mq135Ppm(float V, float B) {
  if (isnan(B) || V < HATALI_V) return NAN;
  float r = rsOrani(V, B) * MQ135_HAVA;
  if (r >= MQ135_HAVA) return 0;
  const float egim = (log10f(1.346f) - log10f(2.835f)) / (log10f(200.0f) - 1.0f);
  return fminf(powf(10.0f, 1.0f + (log10f(r) - log10f(2.835f)) / egim), 10000.0f);
}

void yayinlaSayi(const char* feed, float deger, int basamak) {
  if (isnan(deger)) return;                         // DHT okunamadiysa o feed'i atla
  char metin[16];
  snprintf(metin, sizeof(metin), "%.*f", basamak, deger);
  yayinla(feed, metin);
}


void adafruitGonder(float T, float H, float V2, float V135, const char* durum) {
  if (!mqtt.connected()) return;

  int risk = -1;                                   
  if (strcmp(durum, "Normal") == 0)  risk = NORMAL;
  if (strcmp(durum, "Dikkat") == 0)  risk = DIKKAT;
  if (strcmp(durum, "Tehlike") == 0) risk = TEHLIKE;
  char riskMetin[4]; snprintf(riskMetin, sizeof(riskMetin), "%d", risk);

  bool degisti = strcmp(durum, son_gonderilen_durum) != 0;
  bool zamani_geldi = millis() - son_adafruit_ms >= ADAFRUIT_ARALIK_MS;

  if (zamani_geldi && butceVar(6)) {
    son_adafruit_ms = millis();
    yayinlaSayi(FEED_SICAKLIK, T, 1);
    yayinlaSayi(FEED_NEM, H, 0);
    yayinlaSayi(FEED_MQ2, mq2Ppm(V2, mq[0].B), 0);         // tahmini duman ppm
    yayinlaSayi(FEED_MQ135, mq135Ppm(V135, mq[1].B), 0);   // tahmini CO esdegeri ppm
    yayinla(FEED_DURUM, durum);
    yayinla(FEED_RISK, riskMetin);
    strncpy(son_gonderilen_durum, durum, sizeof(son_gonderilen_durum) - 1);
    Serial.printf("-> Adafruit IO'ya gonderildi (bu dakika %d veri)\n", dakika_sayac);
  } else if (degisti && butceVar(2)) {
    yayinla(FEED_DURUM, durum);
    yayinla(FEED_RISK, riskMetin);
    strncpy(son_gonderilen_durum, durum, sizeof(son_gonderilen_durum) - 1);
    Serial.printf("-> Durum degisti, hemen gonderildi: %s\n", durum);
  }
}


void ledYak(const char* durum) {
#ifdef RGB_BUILTIN
  uint8_t r = 0, g = 0, b = 0;
  if      (strcmp(durum, "Tehlike") == 0) { r = 40; }
  else if (strcmp(durum, "Dikkat")  == 0) { r = 30; g = 15; }
  else if (strcmp(durum, "Normal")  == 0) { g = 30; }
  else                                    { b = 30; }   // Isiniyor
  rgbLedWrite(RGB_BUILTIN, r, g, b);
#endif
}


unsigned long son_olcum_ms = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("=== Orman yangini erken uyari sistemi ===");

  dht.begin();
  ledYak("Isiniyor");

  
  nvs.begin("yangin", false);
  if (nvs.isKey("taban_mq2") && nvs.isKey("taban_mq135")) {
    B_nvs[0] = nvs.getFloat("taban_mq2", 0);
    B_nvs[1] = nvs.getFloat("taban_mq135", 0);
    nvs_var = true; ilk_acilis = false;
    Serial.printf("NVS'te kayitli taban var: MQ-2 %.3f V, MQ-135 %.3f V\n", B_nvs[0], B_nvs[1]);
  } else {
    Serial.println("NVS bos: ilk acilis kurali gecerli (temiz havada acmalisin).");
  }

  wifiBaglan();                      
  mqtt.setServer(MQTT_SUNUCU, MQTT_PORT);
  mqtt.setCallback(mqttMesajGeldi);   // komut gelince cagrilacak fonksiyon
  mqtt.setBufferSize(512);            // gelen Adafruit IO mesajlari icin yeterli yer
  mqtt.setSocketTimeout(3);           // broker cevap vermezse en fazla 3 sn bekle

  Serial.println("Isinma basladi: model en erken ~3.7 dk sonra karar verecek.");
  son_olcum_ms = millis();
}

void loop() {
  baglantiyiKoru();
  mqtt.loop();                        // baglantiyi canli tutar, gelen komutlari isler

  // millis() tabanli zamanlayici: tam 2000 ms'de bir olcum 
  if (millis() - son_olcum_ms < ORNEK_MS) return;
  son_olcum_ms += ORNEK_MS;
  if (millis() - son_olcum_ms > ORNEK_MS) son_olcum_ms = millis();   // cok geride kaldiysak toparlan

 
  float V2   = aoVoltajiOku(MQ2_PIN);
  float V135 = aoVoltajiOku(MQ135_PIN);
  float H    = dht.readHumidity();
  float T    = dht.readTemperature();

  bool pencere_hazir = olcum_isle(T, H, V2, V135);
  const char* durum = (pencere_hazir && ekran_karar >= 0) ? SINIF_ADI[ekran_karar] : "Isınıyor";

  Serial.printf("#%d  T=%s  H=%s  MQ2=%.3f V  MQ135=%.3f V  | %s | WiFi:%s MQTT:%s\n",
                n,
                isnan(T) ? "--" : String(T, 1).c_str(),
                isnan(H) ? "--" : String(H, 0).c_str(),
                V2, V135, durum,
                WiFi.status() == WL_CONNECTED ? "ok" : "YOK",
                mqtt.connected() ? "ok" : "YOK");

  adafruitGonder(T, H, V2, V135, durum);
  ledYak(durum);
}