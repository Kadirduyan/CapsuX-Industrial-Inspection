<div align="center">

# CapsuX — Yapay Zeka Destekli Endüstriyel Kapsül Kalite Kontrol ve Ayırma Sistemi

**YOLOv8 tabanlı gerçek zamanlı görüntü işleme + Arduino kontrollü servo ayırıcı ile hareket hâlindeki kapsülleri inceleyen, hatalıları otomatik olarak hattan ayıran uçtan uca bir prototip**

[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white)](https://isocpp.org/)
[![Qt6](https://img.shields.io/badge/Qt-6.12-41CD52?style=for-the-badge&logo=qt&logoColor=white)](https://www.qt.io/)
[![YOLOv8n](https://img.shields.io/badge/YOLOv8n-Ultralytics-00FFFF?style=for-the-badge&logo=ultralytics&logoColor=black)](https://ultralytics.com/)
[![ONNX Runtime](https://img.shields.io/badge/ONNX_Runtime-1.20.1-005CED?style=for-the-badge&logo=onnx&logoColor=white)](https://onnxruntime.ai/)
[![OpenCV](https://img.shields.io/badge/OpenCV-4.14-5C3EE8?style=for-the-badge&logo=opencv&logoColor=white)](https://opencv.org/)
[![Arduino](https://img.shields.io/badge/Arduino-UNO-00979D?style=for-the-badge&logo=arduino&logoColor=white)](https://www.arduino.cc/)
[![CMake](https://img.shields.io/badge/CMake-3.16%2B-064F8C?style=for-the-badge&logo=cmake&logoColor=white)](https://cmake.org/)

*Sakarya Üniversitesi — Bilgisayar Mühendisliği, BSM 401 Mühendislik Tasarımı Projesi*

</div>

---

## İçindekiler

1. [Proje Özeti](#1-proje-özeti)
2. [Sistem Nasıl Çalışır? (Adım Adım)](#2-sistem-nasıl-çalışır-adım-adım)
3. [Fiziksel Prototip](#3-fiziksel-prototip)
4. [Operatör Arayüzü (Qt6 HMI)](#4-operatör-arayüzü-qt6-hmi)
5. [Yapay Zeka Modeli: Veri Seti, Eğitim ve Sonuçlar](#5-yapay-zeka-modeli-veri-seti-eğitim-ve-sonuçlar)
6. [Görüntü Yakalama: Sensör Tetikli Seri Çekim](#6-görüntü-yakalama-sensör-tetikli-seri-çekim)
7. [Sistem Mimarisi ve Haberleşme Protokolü](#7-sistem-mimarisi-ve-haberleşme-protokolü)
8. [Donanım Bileşenleri ve Bağlantı Şeması](#8-donanım-bileşenleri-ve-bağlantı-şeması)
9. [Klasör Yapısı](#9-klasör-yapısı)
10. [Kurulum, Derleme ve Çalıştırma](#10-kurulum-derleme-ve-çalıştırma)
11. [Modeli Yeniden Eğitmek](#11-modeli-yeniden-eğitmek)
12. [Karşılaşılan Mühendislik Problemleri ve Çözümleri](#12-karşılaşılan-mühendislik-problemleri-ve-çözümleri)
13. [Sınırlamalar ve Gelecek Çalışmalar](#13-sınırlamalar-ve-gelecek-çalışmalar)
14. [Geliştirici](#14-geliştirici)

### Fiziksel Prototip: Kapsül Rampası ve Ayırma Bandı

Kapsüller yerçekimiyle beslenen eğimli kanalda ilerler: girişteki **TCRT5000 optik sensör** kapsülü algılar, kanalın üstündeki **USB kamera** görüntüyü alır, kanal sonundaki **SG90 servo ayırıcı** kapsülü sağlam / hatalı hattına yönlendirir.

| Yandan görünüm | Üstten görünüm |
| :---: | :---: |
| <img src="docs/images/capsux_rampa_yan.jpg" alt="CapsuX kapsül rampası yandan görünüm" width="480"> | <img src="docs/images/capsux_rampa_ust.jpg" alt="CapsuX kapsül rampası üstten görünüm" width="300"> |

---

## 1. Proje Özeti

**CapsuX**, ilaç üretim hatlarındaki görsel kalite kontrol sürecinin küçük ölçekli, çalışan bir modelidir. Eğimli bir rampadan kayan kırmızı kapsüller:

1. Kızılötesi bir **sensör** tarafından algılanır,
2. Rampanın üstündeki **USB kamera** ile fotoğraflanır,
3. Bilgisayarda çalışan **YOLOv8n yapay zeka modeli** tarafından *sağlam* veya *hatalı* (kırık, kesik, yarım, küçük parça) olarak sınıflandırılır,
4. Karar seri port üzerinden **Arduino**'ya gönderilir; hatalı kapsüllerde **servo kol** inerek kapsülü *hatalı kutusuna* saptırır, sağlam kapsüller doğrudan *sağlam kutusuna* akar.

Tüm süreç operatörün izlediği koyu temalı endüstriyel bir **Qt6 C++ kontrol paneli** (HMI) üzerinden yönetilir. Yapay zeka çıkarımı internet bağlantısı veya GPU gerektirmeden, dizüstü bilgisayarın işlemcisinde **kare başına ~30 ms**'de çalışır (Edge AI).

**Öne çıkan özellikler**

| Özellik | Açıklama |
| :--- | :--- |
| Gerçek yapay zeka kararı | Kendi çektiğimiz 200 fotoğraflık veri setiyle eğitilen YOLOv8n modeli, ONNX Runtime ile C++ uygulamasının içinde çalışır |
| Güvenli (fail-safe) karar kuralı | Yalnızca **%80 ve üzeri güvenle "sağlam"** bulunan kapsül geçer; hatalı, emin olunamayan veya görülemeyen her kapsül reddedilir |
| Sensör tetikli seri çekim | Sensör tetiklendiğinde ~0,7 sn boyunca tüm kareler puanlanır, kapsülün **en net ve kadraj ortasında** olduğu kare modele verilir |
| Donanım kesmesi | TCRT5000 sensörü Arduino'nun `INT0` kesmesine bağlıdır; çift tetiklenmeye karşı 600 ms yazılımsal kilit vardır |
| Kalıcı ayarlar | Tetik gecikmesi, parlaklık ve pozlama `QSettings` ile kaydedilir, program yeniden açıldığında geri yüklenir |
| Veri seti toplama modu | Aynı arayüzden tek tuşla (`S` / `H`) veya sensör tetikleyince otomatik olarak etiketli fotoğraf toplanabilir |

---

## 2. Sistem Nasıl Çalışır? (Adım Adım)

```
 Kapsül rampaya bırakılır
          │
          ▼
 ① TCRT5000 IR sensör kapsülü görür ──► Arduino kesmesi (D2) ──► "KAPSUL_GELDI" (seri port)
          │
          ▼
 ② CapsuX seri çekimi başlatır: tetikten sonraki ~100–800 ms arasındaki tüm kamera kareleri
    kırmızı piksel analizine göre puanlanır (kapsül tam görünüyor mu, kadrajın ortasında mı?)
          │
          ▼
 ③ Kapsül kadrajdan çıkmaya başlayınca en iyi kare YOLOv8n modeline verilir (~30 ms)
          │
          ▼
 ④ Karar:  "sağlam" ve güven ≥ %80  ──► 'G' komutu ──► servo kol yukarıda kalır ──► SAĞLAM kutusu
           diğer tüm durumlar        ──► 'R' komutu ──► servo kol 650 ms iner    ──► HATALI kutusu
          │
          ▼
 ⑤ Arduino "KABUL" / "RED" cevabı verir ──► sayaçlar ve hata oranı güncellenir,
    analiz edilen kare modelin çizdiği kutu ve güven skoru ile ekranda gösterilir
```

Ölçülen uçtan uca süre: kararın servoya gönderilmesi tetikten itibaren tipik olarak **+360 ms ile +640 ms** arasındadır (arayüzde her kapsül için "Karar: tetikten +… ms sonra" olarak gösterilir). Bu süre kapsül servoya ulaşmadan önce kolun inmesine yetmektedir.

---

## 3. Fiziksel Prototip

Rampa karton, mukavva ve siyah PVC şeritten el yapımıdır. Kapsül girişte V şeklindeki huniden geçerek kanala oturur; kanalın ortasındaki karton köprünün üstüne kamera, kanal sonuna servo kol yerleştirilmiştir.

| Üstten görünüm (güncel) | Yandan görünüm (güncel) |
| :---: | :---: |
| <img src="docs/images/sistem_ust_gorunum.webp" alt="CapsuX üstten görünüm: sensör, kamera köprüsü, servo ve breadboard" width="420"> | <img src="docs/images/sistem_yan_gorunum.webp" alt="CapsuX yandan görünüm: eğimli rampa, kamera köprüsü ve servo" width="420"> |

| İlk prototip — yandan | İlk prototip — üstten |
| :---: | :---: |
| <img src="docs/images/capsux_rampa_yan.jpg" alt="CapsuX kapsül rampası yandan görünüm" width="420"> | <img src="docs/images/capsux_rampa_ust.jpg" alt="CapsuX kapsül rampası üstten görünüm" width="300"> |

**Rampa üzerindeki yerleşim (yukarıdan aşağıya akış yönünde):**

1. **Giriş hunisi:** Kapsülün kanala düz ve ortalı girmesini sağlar.
2. **TCRT5000 IR sensör:** Huninin hemen çıkışında, kanalın üstünde. Kapsül geçerken dijital çıkışı düşer (FALLING kenar).
3. **Kamera köprüsü:** Kanalın tam üstünde, kanala dik bakan AselsanNet AC-1080 USB kamera. Sensörden kamera kadrajının ortasına geçiş süresi ~450 ms olarak kalibre edilmiştir.
4. **Servo ayırıcı:** Kanal sonunda, çubuk kollu SG90 servo. Normalde kol **yukarıda (90°)** durur, kapsül düz geçer. `R` komutunda kol **0°'ye iner**, kapsülü hatalı kutusuna saptırır ve 650 ms sonra tekrar kalkar.
5. **Aydınlatma:** Sistemde sabit lamba yoktur; kısa pozlama (bulanıklığı önlemek için) ile birlikte elde tutulan telefon feneri kullanılır. Veri seti de aynı koşullarda çekildiği için model bu ışığa alışkındır.

Montaj adımlarının fotoğraflı anlatımı: [`docs/LEGO_Rampa_Kilavuzu/`](docs/LEGO_Rampa_Kilavuzu) ve [`docs/CapsuX_Milimetrik_Rampa_ve_Uygulama_Rehberi.pdf`](docs/CapsuX_Milimetrik_Rampa_ve_Uygulama_Rehberi.pdf).

---

## 4. Operatör Arayüzü (Qt6 HMI)

<div align="center">
<img src="docs/images/hmi_yapay_zeka_karar.webp" alt="CapsuX operatör arayüzü: canlı kamera, yapay zeka analizi ve üretim sayaçları" width="900">

*Gerçek çalışma anından ekran görüntüsü: model kapsülü %85,5 güvenle "sağlam" buldu, tetikten +636 ms sonra `G` komutu gönderildi.*
</div>

| Panel | İşlev |
| :--- | :--- |
| **Ana Kamera Akışı** | Canlı görüntü, kamera seçici (AselsanNet / laptop kamerası / simülasyon), çözünürlük–codec–**ölçülen FPS** bilgisi (20 FPS altında uyarı) |
| **Yapay Zeka Analizi (YOLOv8n)** | Modele verilen kare; modelin bulduğu kutu, sınıf ve güven skoru; karar başlığı (GEÇTİ / REDDEDİLDİ / emin olunamadı), kullanılan karenin ve kararın tetikten kaç ms sonra olduğu |
| **Üretim Sayaçları** | Kabul edilen, reddedilen ve anlık hata oranı `(Red / Toplam) × 100` |
| **Donanım ve Haberleşme Durumu** | COM port seçimi/bağlantı, Arduino, motor, sensör (son tetik numarası), kamera durumu ve **çıkarım süresi (ms)** |
| **Operatör Kontrolleri** | Sistemi başlat, acil durdurma, sayaçları sıfırla |
| **Kamera ve Veri Seti Çekimi** | Parlaklık, pozlama, **tetik gecikmesi** kaydırıcıları; sensör tetikleyince ne yapılacağı (sadece yapay zeka / test_tetik / sağlam / hatalı klasörüne kaydet); `S` ve `H` kısayollu manuel çekim |
| **Kalibrasyon ve Servo Açı Testi** | Canlı servo açısı (0–180°), kalibre et, kabul/red test butonları |

---

## 5. Yapay Zeka Modeli: Veri Seti, Eğitim ve Sonuçlar

### 5.1. Veri seti

Veri seti tamamen bu prototip üzerinde, sistemin kendi seri çekim özelliğiyle toplandı:

| Sınıf | Fotoğraf | İçerik |
| :--- | :---: | :--- |
| `0 — saglam` | 98 | Tam boy, kusursuz kırmızı kapsüller (düz ve hafif eğik konumlarda) |
| `1 — hatali` | 102 | Kırık, kesik (%70'lik / %30'luk parçalar), küçük parçalar, ezik kapsüller |

- Çözünürlük **640×480**, aynı kamera ve aynı telefon feneri ışığı.
- Karanlık, bulanık ve kapsülün kadrajdan taştığı fotoğraflar elle ayıklandı.
- **Otomatik etiketleme:** Kapsül tek renk (kırmızı) olduğu için sınırlayıcı kutular elle çizilmedi; [`ai/autolabel.ps1`](ai/autolabel.ps1) betiği kırmızı pikselleri 8-komşuluklu bağlı bileşenlere ayırıp en büyük bileşenin etrafına YOLO formatında kutu yazdı. Ray üzerindeki kırmızı yansımalar bileşen birleştirme kuralı ile elendi. Her kutu örnek tablolar üzerinde gözle kontrol edildi.
- Eğitim/doğrulama ayrımı: 153 eğitim / 37 doğrulama fotoğrafı (her 5 fotoğraftan biri doğrulamaya). Etiketli veri seti: [`ai/capsux_yolo/`](ai/capsux_yolo).

### 5.2. Eğitim

| Parametre | Değer |
| :--- | :--- |
| Model | YOLOv8n (Ultralytics, COCO ön eğitimli ağırlıklarla transfer öğrenme) |
| Ortam | Google Colab, NVIDIA T4 GPU — not defteri: [`ai/CapsuX_YOLOv8_Egitim.ipynb`](ai/CapsuX_YOLOv8_Egitim.ipynb) |
| Girdi boyutu | 640×640 (letterbox) |
| Epoch | 120 (erken durdurma sabrı 40), batch 16 |
| Veri artırma | HSV (ton 0.01, doygunluk 0.4, parlaklık 0.5 — telefon ışığındaki değişim için), ±15° döndürme, %10 kaydırma, %30 ölçek, yatay/dikey çevirme, mosaic |
| Dışa aktarma | ONNX, opset 12, sabit girdi `1×3×640×640`, çıktı `1×6×8400` |

### 5.3. Sonuçlar

**Doğrulama seti (Ultralytics):** mAP@50 ≈ **0.99–1.00**, mAP@50-95 ≈ **0.89**, kesinlik ≈ 0.96–0.99, duyarlılık ≈ 0.98–1.00.

| Karmaşıklık matrisi | Eğitim grafikleri |
| :---: | :---: |
| <img src="docs/images/egitim_confusion_matrix.png" alt="Karmaşıklık matrisi" width="420"> | <img src="docs/images/egitim_grafikleri.png" alt="Eğitim kayıp ve metrik grafikleri" width="460"> |

| Doğrulama — gerçek etiketler | Doğrulama — model tahminleri |
| :---: | :---: |
| <img src="docs/images/egitim_val_etiketleri.jpg" alt="Doğrulama seti gerçek etiketleri" width="420"> | <img src="docs/images/egitim_val_tahminleri.jpg" alt="Doğrulama seti model tahminleri" width="420"> |

**C++ uygulaması içinde, gerçek karar kuralıyla test** (`capsux_ai_test.exe`, 200 fotoğrafın tamamı, %80 eşiği):

| Gerçek sınıf | Geçti (G) | Reddedildi (R) |
| :--- | :---: | :---: |
| Sağlam (98) | 83 | 15 |
| Hatalı (102) | **0** | **102** |

- **Hiçbir hatalı kapsül geçmedi.** Reddedilen 15 sağlam kapsül çoğunlukla bulanık veya eğik çekilmiş karelerdir; sistem kararsız kaldığında bilerek reddetme yönünde hata yapar (ilaç sektöründe hatalı ürünün geçmesi, sağlam ürünün fire verilmesinden çok daha maliyetlidir).
- Ortalama çıkarım süresi **~28–35 ms** (dizüstü bilgisayar işlemcisi, GPU yok).

<div align="center">
<img src="docs/images/ai_ornek_tahminler.jpg" alt="Modelin sağlam ve hatalı kapsüller üzerindeki örnek tahminleri" width="900">

*Üst sıra: sağlam kapsüller → GEÇTİ (G). Alt sıra: kırık / kesik / yarım kapsüller → RED (R). Kutular ve skorlar CapsuX'in C++ çıkarım kodu tarafından çizilmiştir.*
</div>

### 5.4. Karar kuralı neden %80?

Veri setindeki sağlam kapsüllerin büyük çoğunluğu model tarafından %80–91 güvenle "sağlam" bulunurken, gerçek bantta denenen az kesik bir kapsül %65,7 ile "sağlam" çıktı. Eşik %50'den %80'e yükseltilerek bu tür sınırda kalan kapsüllerin de reddedilmesi sağlandı. Kural `qt/src/mainwindow.cpp` içinde `finishBurstCapture()` fonksiyonundadır.

### 5.5. C++ entegrasyonu (neden ONNX Runtime C API?)

Arayüz **MinGW** ile derlenirken, hazır OpenCV paketi **MSVC** ile derlenmiştir. İki derleyicinin C++ ikili arayüzleri (`std::string`, `std::vector` yerleşimi) farklı olduğu için OpenCV'nin `cv::dnn` modülünü MinGW'den çağırmak güvenli değildir. Bu nedenle:

- Model **ONNX Runtime 1.20.1**'in yalnızca **C arayüzü** ile çalıştırılır (C arayüzü derleyiciden bağımsızdır).
- `onnxruntime.dll` derleme sırasında bağlanmaz; çalışma anında `QLibrary` ile **tam yol**dan yüklenir ve `OrtGetApiBase()` ile API tablosu alınır. (Tam yol, Windows'un System32 içindeki eski `onnxruntime.dll`'inin yanlışlıkla yüklenmesini de önler.)
- Ön işleme (letterbox 640×640, gri 114 dolgu, RGB, `[0,1]` NCHW) ve son işleme (8400 aday kutu içinden en yüksek skorlu kutu) Ultralytics ile birebir aynı mantıkla `qt/src/yolodetector.cpp` içinde yazılmıştır.
- Program açılışında model boş bir kareyle bir kez "ısıtılır", böylece ilk kapsülde gecikme olmaz.
- Model veya DLL bulunamazsa uygulama çökmez, simülasyon moduna geçer.

---

## 6. Görüntü Yakalama: Sensör Tetikli Seri Çekim

Hareket eden kapsülün tek bir sabit anda fotoğrafını çekmek, kapsülün kadrajın kenarında veya bulanık yakalanmasına yol açıyordu. Bunun yerine:

1. Sensör tetiklendiği andaki (kapsülsüz) kare **arka plan** olarak saklanır.
2. Kalibre edilen gecikme (varsayılan 450 ms) etrafındaki **±350 ms** penceresindeki tüm kareler puanlanır:
   - Kırmızı piksel: `R ≥ 90`, `R > G + 45`, `R > B + 45` (arka planda da kırmızı olan pikseller — ör. turuncu servo kablosu — yok sayılır).
   - Kırmızı bölge kadrajın sol/sağ kenarına değiyorsa kapsül yarım görünüyordur → çok düşük puan.
   - Tam görünen kareler arasında **kadraj ortasına en yakın** olan seçilir.
3. **Erken bitiş:** Kapsül tam görünür hâlde yakalandıktan sonra kadrajdan çıkmaya başladığı an pencerenin sonu beklenmeden karar verilir; böylece komut servoya daha erken ulaşır.
4. Kalibrasyon için *test_tetik* modunda son seri çekimin tüm kareleri `dataset/_seri_son/` klasörüne `sıra_+ofset(ms)_puan[_SECILEN].jpg` adıyla yazılır; seçilen karenin ofsetine bakılarak "Tetik Gecikme" kaydırıcısı ayarlanır.

Hesaplama OpenCV'ye yeni fonksiyon eklemeden, düz C++ ile 4 pikselde bir örnekleyerek yapılır (kare başına < 1 ms).

---

## 7. Sistem Mimarisi ve Haberleşme Protokolü

```
┌──────────────────────────────────────────────────────────────────────────────┐
│                       CapsuX KONTROL PANELİ (Qt6 C++, MinGW)                 │
│                                                                              │
│  OpenCV VideoCapture ──► Seri çekim & kare puanlama ──► YoloDetector         │
│  (DirectShow, 640x480,     (kırmızı piksel, kenar,        (ONNX Runtime C API,│
│   ~30 FPS, pozlama -8)      ortaya yakınlık)               YOLOv8n, ~30 ms)   │
│                                                                │             │
│  Canlı görüntü │ AI analiz paneli │ Sayaçlar │ QSettings       ▼             │
│                                               Karar: G (geç) / R (reddet)    │
└───────────────────────▲──────────────────────────────────────┬───────────────┘
                        │  USB Seri Port — 9600 baud, 8N1       │
        "KAPSUL_GELDI"  │  "KABUL" / "RED" / "DURUM: ..."       │  'S' 'E' 'C' 'G' 'R' 'A:<açı>'
┌───────────────────────┴──────────────────────────────────────▼───────────────┐
│                           ARDUINO UNO FIRMWARE                               │
│  TCRT5000 IR sensör ──► D2 / INT0 (FALLING) ──► 600 ms tetik kilidi           │
│  SG90 servo        ◄── D9 (PWM)  90° = açık (sağlam geçer), 0° = red (650 ms) │
└──────────────────────────────────────────────────────────────────────────────┘
```

### 7.1. Seri port protokolü

| Komut / Mesaj | Yön | Anlamı | Tepki |
| :---: | :---: | :--- | :--- |
| `S` | PC ➔ Arduino | Sistemi başlat | `sistemAktif = true`, kol 90°, `DURUM: SISTEM_AKTIF` |
| `E` | PC ➔ Arduino | Acil durdurma | `sistemAktif = false` (sensör mesajları gönderilmez), kol 90°, `DURUM: ACIL_DURDURULDU` |
| `C` | PC ➔ Arduino | Kalibrasyon | Kol 90° açık konuma, `DURUM: KALIBRE_EDILDI` |
| `G` | PC ➔ Arduino | Sağlam — geçir | Kol 90°'de kalır, `KABUL` |
| `R` | PC ➔ Arduino | Hatalı — reddet | Kol 0°'ye iner, 650 ms bekler, 90°'ye kalkar, `RED` |
| `A:<0-180>` | PC ➔ Arduino | Canlı açı testi | Servo verilen açıya gider, `DURUM: SERVO_ACI=<açı>` |
| `SISTEM_BASLATILDI` | Arduino ➔ PC | Açılış mesajı | Arayüzde Arduino "Bağlı ve Aktif" olur |
| `KAPSUL_GELDI` | Arduino ➔ PC | Sensör tetiklendi | Seri çekim + yapay zeka kararı başlar |
| `KABUL` / `RED` | Arduino ➔ PC | Ayırma onayı | İlgili sayaç ve hata oranı güncellenir |

### 7.2. Firmware ayrıntıları

- Sensör kesme fonksiyonu (`kapsulGordu`) yalnızca bir bayrak kurar; seri port yazımı `loop()` içinde yapılır (kesme içinde `Serial` kullanılmaz).
- Tek kapsülün sensör önünden geçerken birden fazla FALLING kenar üretmesi ölçüldü (~253 ms arayla 2 tetik). Son geçerli tetikten **600 ms** geçmeden gelen kenarlar `millis()` ile yok sayılır.
- Gelen komutlar satır sonuna kadar tamponlanır (en fazla 32 karakter), böylece `A:120` gibi çok karakterli komutlar da güvenle işlenir.

---

## 8. Donanım Bileşenleri ve Bağlantı Şeması

| Bileşen | Model | Bağlantı |
| :--- | :--- | :--- |
| Mikrodenetleyici | Arduino UNO (ATmega328P) | USB ile bilgisayara (COM3) |
| Kapsül sensörü | TCRT5000 kızılötesi yansıma modülü | `D0` ➔ **D2**, `VCC` ➔ 5V, `GND` ➔ GND |
| Ayırıcı | SG90 mikro servo + karton çubuk kol | Sinyal (turuncu) ➔ **D9**, kırmızı ➔ 5V, kahverengi ➔ GND |
| Kamera | AselsanNet AC-1080 USB webcam | USB; DirectShow indeks 0 |
| Aydınlatma | Telefon feneri (elde) | — |
| Mekanik | Karton/mukavva rampa, V-huni, kamera köprüsü, siyah PVC kanal | — |

**Kamera ayarları (kodda sabitlenmiş, arayüzden değiştirilebilir):** DirectShow, MJPG istenir; kamera yalnızca YUY2 verdiği için 1280×720'de ~10 FPS kalıyordu, bu yüzden otomatik olarak **640×480 / ~30 FPS**'e düşülür. Manuel pozlama **-8** (~4 ms) — hareketli kapsülde bulanıklığı önler.

---

## 9. Klasör Yapısı

```text
CapsuX/
├── arduino/Arduino_Firmware/
│   └── Arduino_Firmware.ino          # Sensör kesmesi (D2), tetik kilidi, servo (D9), seri komutlar
├── qt/
│   ├── CMakeLists.txt                # Qt6 + OpenCV (MinGW köprüsü) + ONNX Runtime yapılandırması
│   ├── src/
│   │   ├── main.cpp
│   │   ├── mainwindow.h / .cpp       # HMI, kamera, seri port, seri çekim, yapay zeka kararı
│   │   ├── yolodetector.h / .cpp     # ONNX Runtime C API ile YOLOv8 çıkarımı (letterbox + son işleme)
│   │   └── ai_test_main.cpp          # capsux_ai_test: modeli fotoğraf klasörleri üzerinde test eden konsol aracı
│   └── ui/mainwindow.ui              # Koyu temalı endüstriyel arayüz tasarımı
├── ai/
│   ├── best.onnx                     # Eğitilmiş YOLOv8n modeli (uygulamanın kullandığı)
│   ├── CapsuX_YOLOv8_Egitim.ipynb    # Colab eğitim not defteri
│   ├── autolabel.ps1                 # Kırmızı piksel tabanlı otomatik YOLO etiketleyici
│   ├── autolabel_report.tsv          # Etiketleme raporu (kutu, bileşen büyüklüğü)
│   ├── capsux_yolo/                  # Etiketli veri seti (images/ + labels/, train/val, data.yaml)
│   └── egitim_sonuclari/capsux/      # Ultralytics çıktıları: grafikler, matrisler, best.pt
├── third_party/onnxruntime-win-x64-1.20.1/   # ONNX Runtime başlıkları ve DLL'i (MIT lisansı)
├── docs/
│   ├── images/                       # README görselleri (prototip, arayüz, eğitim sonuçları)
│   ├── LEGO_Rampa_Kilavuzu/          # Rampa, sensör ve servo montaj adımlarının fotoğrafları
│   ├── Rapor_LaTeX/                  # BSM 401 tasarım raporu LaTeX kaynakları
│   ├── PROJE_RAPORU.md
│   ├── CapsuX_BSM401_Muhendislik_Tasarimi_Raporu.pdf
│   └── CapsuX_Milimetrik_Rampa_ve_Uygulama_Rehberi.pdf
├── baslat.bat                        # Derlenmiş CapsuX.exe'yi tek tıkla açar
└── otomatik_guncelle.bat             # Tek tıkla commit & push betiği
```

> Ham fotoğraf klasörü `dataset/` (sağlam / hatalı / test_tetik) `.gitignore` ile dışarıda tutulur; aynı fotoğraflar etiketli hâlleriyle `ai/capsux_yolo/` içindedir.

---

## 10. Kurulum, Derleme ve Çalıştırma

### 10.1. Gereksinimler

- Windows 10/11 (64 bit)
- **Qt 6.x** — *Desktop Qt MinGW 64-bit* kiti, `Widgets` ve `SerialPort` modülleri
- **OpenCV 4.14** — `C:/opencv` dizinine (resmi Windows paketi). MinGW ile kullanım için gereken sembol köprüsü (`dlltool` + `.def`) CMake tarafından otomatik üretilir.
- **ONNX Runtime 1.20.1** — depoda `third_party/` altında hazır gelir, ayrıca kurulum gerekmez.
- **Arduino IDE** (firmware yüklemek için)

### 10.2. Derleme

**Qt Creator ile:** `qt/CMakeLists.txt` dosyasını açın, *Desktop Qt 6.x MinGW 64-bit* kitini seçin, `Ctrl+R`.

**Komut satırı ile:**

```bash
git clone https://github.com/Kadirduyan/CapsuX-Industrial-Inspection.git
cd CapsuX-Industrial-Inspection
cmake -S qt -B qt/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build qt/build
```

Derleme sonunda `CapsuX.exe`'nin yanına otomatik olarak kopyalanır: Qt DLL'leri (`windeployqt`), `opencv_world4140.dll`, `onnxruntime.dll` ve `best.onnx`.

### 10.3. Arduino

1. `arduino/Arduino_Firmware/Arduino_Firmware.ino` dosyasını Arduino IDE ile açıp Arduino UNO'ya yükleyin.
2. Arduino IDE'nin Seri Port Ekranını kapatın (port meşgul kalmasın).

### 10.4. Çalıştırma

1. `baslat.bat` ile CapsuX'i açın. *Çıkarım Hızı* alanında `Hazır (… ms)` yazıyorsa model yüklenmiştir.
2. COM portunu seçip **Bağlan**, ardından **Başlat**'a basın.
3. **Red Test (Bariyer İndir)** ile servo kolun inip kalktığını kontrol edin.
4. Telefon fenerini kanalın üzerine tutun ve kapsülleri rampaya bırakın.

### 10.5. Modeli fotoğraflar üzerinde test etmek

```bash
cd qt/build
capsux_ai_test.exe onnxruntime.dll best.onnx ../../dataset/saglam ../../dataset/hatali
```

Klasör adında `saglam` / `hatali` geçiyorsa doğru/yanlış sayılır ve karmaşıklık tablosu ile ortalama süre yazdırılır. `AI_VERBOSE=1` her fotoğrafın sonucunu, `AI_SAVE_DIR=<klasör>` kutusu çizilmiş fotoğrafları kaydeder.

---

## 11. Modeli Yeniden Eğitmek

1. CapsuX'te *Sensör Tetikleyince: Sağlam / Hatalı Klasörüne Kaydet* seçeneğiyle yeni fotoğraflar toplayın (`dataset/saglam`, `dataset/hatali`).
2. `ai/autolabel.ps1` ile YOLO etiketlerini ve `ai/capsux_yolo/` klasörünü yeniden üretin, `capsux_yolo.zip` olarak sıkıştırın.
3. `ai/CapsuX_YOLOv8_Egitim.ipynb` not defterini Google Colab'da (T4 GPU) açıp hücreleri sırayla çalıştırın; son hücre `best.onnx` dosyasını indirir.
4. İndirilen dosyayı `ai/best.onnx` üzerine kopyalayıp projeyi yeniden derleyin.

---

## 12. Karşılaşılan Mühendislik Problemleri ve Çözümleri

| Problem | Kök neden | Çözüm |
| :--- | :--- | :--- |
| Fotoğraflar bulanık | Otomatik pozlama hareketli kapsül için çok uzun | Manuel pozlama -8 + telefon feneri; ayarlar `QSettings` ile kalıcı |
| 1280×720'de kapsül kaçıyordu | Kamera MJPG vermiyor, YUY2'de yalnızca ~10 FPS | Codec kontrolü; MJPG yoksa otomatik 640×480 / ~30 FPS |
| Tek kapsül iki kez sayılıyordu | Sensör tek geçişte birden fazla kenar üretiyor | Firmware'de 600 ms `millis()` tetik kilidi |
| Sabit gecikmeli çekimde kapsül kenarda/yarım | Kapsülün hızı her seferinde farklı | Sensör tetikli seri çekim + kırmızı piksel puanlama |
| Fener parlaması kare seçimini bozuyordu | İlk yöntem arka plan farkına dayanıyordu | Renk tabanlı (kırmızı) puanlamaya geçildi |
| `cv::dnn` kullanılamadı | MinGW ↔ MSVC C++ ABI uyumsuzluğu | ONNX Runtime C API + çalışma anında DLL yükleme |
| Az kesik kapsül "sağlam" geçti | Model sınırda (%65,7) kararsız | Geçme eşiği %80'e yükseltildi (fail-safe) |
| Karar servoya geç ulaşabilir | Seri çekim penceresi ~800 ms | Kapsül kadrajdan çıkınca erken karar (~+360 ms) |

---

## 13. Sınırlamalar ve Gelecek Çalışmalar

- **Veri seti küçük (200 fotoğraf).** Özellikle az kesik kapsüller ve eğik duran sağlam kapsüllerden daha fazla örnekle yeniden eğitim, %80 eşiğinin yol açtığı gereksiz retleri azaltacaktır.
- **Aydınlatma elle sağlanıyor.** Kamera köprüsüne sabit bir LED halka eklenmesi, sonuçları ışığı tutan kişiden bağımsız hâle getirir.
- **Tek renk kapsül.** Kare seçimi kırmızı renge dayanır; farklı renkli kapsüller için kare seçimi de model tabanlı yapılabilir.
- **Tek kapsül varsayımı.** Aynı anda kadrajda birden fazla kapsül olması durumu ele alınmamıştır (rampa kapsülleri tek tek besler).
- Çıkarımın ayrı bir iş parçacığına (thread) taşınması, yoğun hatta arayüzün akıcılığını artırır.

---

## 14. Geliştirici

**Kadir Duyan**
*Sakarya Üniversitesi — Bilgisayar Mühendisliği (4. Sınıf)*

Bu projenin uçtan uca sistem mimarisi; **EPROM Elektronik San. Tic. A.Ş.** bünyesinde gerçekleştirilen **Edge AI / Bilgisayarlı Görü (Qt6, GStreamer, YOLOv8)** ve **Gömülü Sistemler (STM32, Donanım-Yazılım Entegrasyonu)** mühendislik stajlarında edinilen endüstriyel saha deneyimlerinin doğrudan bir yansıması olarak tasarlanmıştır.

- **GitHub:** [github.com/Kadirduyan](https://github.com/Kadirduyan)
- **LinkedIn:** [linkedin.com/in/kadir-duyan4](https://www.linkedin.com/in/kadir-duyan4)
- **E-posta:** [kadirduyan482@gmail.com](mailto:kadirduyan482@gmail.com)
