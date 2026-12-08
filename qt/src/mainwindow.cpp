#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QDateTime>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QShortcut>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QRandomGenerator>
#include <QMessageBox>
#include <QSettings>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , cap()
    , kameraTimer(new QTimer(this))
    , m_serialPort(new QSerialPort(this))
    , m_clockTimer(new QTimer(this))
    , m_sensorResetTimer(new QTimer(this))
    , m_captureDelayTimer(new QTimer(this))
    , m_acceptedCount(0)
    , m_rejectedCount(0)
    , m_triggerCount(0)
    , m_rejectServoAngle(0)
    , m_captureDelayMs(450)
    , m_goodSavedCount(0)
    , m_defectSavedCount(0)
    , m_autoSavedCount(0)
    , m_emptyFrameCount(0)
    , m_currentDefectState(true)
{
    ui->setupUi(this);

    // Kayıtlı ayarları (tetik gecikmesi, parlaklık, pozlama) slider'lara geri yükle.
    // Kamera açılmadan ÖNCE yapılır ki kamerayiAc() bu değerleri yeni kameraya uygulayabilsin.
    {
        QSettings settings(QStringLiteral("CapsuX"), QStringLiteral("CapsuX"));
        const int delayMs = settings.value(QStringLiteral("captureDelayMs"), 450).toInt();
        const int brightness = settings.value(QStringLiteral("brightness"), ui->sliderBrightness->value()).toInt();
        // Kayıtlı pozlama yoksa -8 (~4 ms) ile başla: hareketli ilaçta bulanıklığı azaltır
        const int exposure = settings.value(QStringLiteral("exposure"), -8).toInt();

        ui->sliderCaptureDelay->blockSignals(true);
        ui->sliderCaptureDelay->setValue(delayMs);
        ui->sliderCaptureDelay->blockSignals(false);
        m_captureDelayMs = ui->sliderCaptureDelay->value();
        ui->lblCaptureDelayValue->setText(QStringLiteral("%1 ms").arg(m_captureDelayMs));

        ui->sliderBrightness->blockSignals(true);
        ui->sliderBrightness->setValue(brightness);
        ui->sliderBrightness->blockSignals(false);
        ui->lblBrightnessValue->setText(QString::number(ui->sliderBrightness->value()));

        ui->sliderExposure->blockSignals(true);
        ui->sliderExposure->setValue(exposure);
        ui->sliderExposure->blockSignals(false);
        ui->lblExposureValue->setText(QString::number(ui->sliderExposure->value()));
    }

    // Kamera seçim kutusunu (ComboBox) indekslerle yapılandır
    // (Windows bu sistemde AselsanNet harici kamerayı İndeks 0, laptop kamerasını İndeks 1 olarak veriyor)
    ui->cmbCamera->blockSignals(true);
    ui->cmbCamera->clear();
    ui->cmbCamera->addItem(QStringLiteral("AselsanNet Harici Kamera (İndeks 0)"), 0);
    ui->cmbCamera->addItem(QStringLiteral("Laptop Kamerası (İndeks 1)"), 1);
    ui->cmbCamera->addItem(QStringLiteral("Diğer Kamera (İndeks 2)"), 2);
    ui->cmbCamera->addItem(QStringLiteral("Simülasyon Akışı"), -1);
    ui->cmbCamera->blockSignals(false);

    // Kamera zamanlayıcısı (30 ms = ~33 FPS) ve ComboBox seçim sinyali
    connect(kameraTimer, &QTimer::timeout, this, &MainWindow::kameraKaresiniGuncelle);
    connect(ui->cmbCamera, &QComboBox::currentIndexChanged, this, &MainWindow::onCameraSelectionChanged);

    // Önce harici AselsanNet kamerayı (#0), bağlı değilse laptop kamerasını (#1), o da yoksa simülasyonu başlat
    if (kamerayiAc(0)) {
        ui->cmbCamera->blockSignals(true);
        ui->cmbCamera->setCurrentIndex(0);
        ui->cmbCamera->blockSignals(false);
    } else if (kamerayiAc(1)) {
        ui->cmbCamera->blockSignals(true);
        ui->cmbCamera->setCurrentIndex(1);
        ui->cmbCamera->blockSignals(false);
    } else {
        ui->cmbCamera->blockSignals(true);
        ui->cmbCamera->setCurrentIndex(3);
        ui->cmbCamera->blockSignals(false);
    }

    // Canlı Tarih / Saat zamanlayıcısı (1 saniyede bir güncellenir)
    connect(m_clockTimer, &QTimer::timeout, this, &MainWindow::updateDateTime);
    m_clockTimer->start(1000);
    updateDateTime();

    // Sensör durumu sıfırlama zamanlayıcısı (son tetiklenme sayısını korur)
    m_sensorResetTimer->setSingleShot(true);
    connect(m_sensorResetTimer, &QTimer::timeout, this, [this]() {
        if (m_triggerCount > 0) {
            ui->lblSensorStatus->setText(QStringLiteral("Hazır (Son Tetik: #%1)").arg(m_triggerCount));
            ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #38bdf8; font-size: 12px; font-weight: bold;"));
        } else {
            ui->lblSensorStatus->setText(QStringLiteral("Bekleniyor..."));
            ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #fbbf24; font-size: 12px; font-weight: bold;"));
        }
    });

    // Seri port sinyalleri
    connect(m_serialPort, &QSerialPort::readyRead, this, &MainWindow::readSerialData);
    connect(m_serialPort, &QSerialPort::errorOccurred, this, &MainWindow::handleSerialError);

    // Donanım ve Haberleşme buton bağlantıları
    connect(ui->btnRefreshPorts, &QPushButton::clicked, this, &MainWindow::refreshSerialPorts);
    connect(ui->btnConnectSerial, &QPushButton::clicked, this, &MainWindow::toggleSerialConnection);

    // Operatör Kontrolleri buton bağlantıları
    connect(ui->btnStart, &QPushButton::clicked, this, &MainWindow::onStartClicked);
    connect(ui->btnEmergencyStop, &QPushButton::clicked, this, &MainWindow::onEmergencyStopClicked);
    connect(ui->btnResetCounters, &QPushButton::clicked, this, &MainWindow::onResetCountersClicked);
    connect(ui->btnCalibrate, &QPushButton::clicked, this, &MainWindow::onCalibrateClicked);
    connect(ui->btnTestAccept, &QPushButton::clicked, this, &MainWindow::onTestAcceptClicked);
    connect(ui->btnTestReject, &QPushButton::clicked, this, &MainWindow::onTestRejectClicked);

    // Kamera Ayarları, Servo Açı ve Veri Seti Çekimi bağlantıları
    connect(ui->sliderBrightness, &QSlider::valueChanged, this, &MainWindow::onBrightnessChanged);
    connect(ui->sliderExposure, &QSlider::valueChanged, this, &MainWindow::onExposureChanged);
    connect(ui->sliderServoAngle, &QSlider::valueChanged, this, &MainWindow::onServoAngleChanged);
    connect(ui->sliderCaptureDelay, &QSlider::valueChanged, this, &MainWindow::onCaptureDelayChanged);
    connect(ui->btnCaptureGood, &QPushButton::clicked, this, &MainWindow::onCaptureGoodClicked);
    connect(ui->btnCaptureDefect, &QPushButton::clicked, this, &MainWindow::onCaptureDefectClicked);

    // Klavye kısayolları: 'S' -> Sağlam Çek, 'H' -> Hatalı Çek
    auto *shortcutGood = new QShortcut(QKeySequence(Qt::Key_S), this);
    connect(shortcutGood, &QShortcut::activated, this, &MainWindow::onCaptureGoodClicked);
    auto *shortcutDefect = new QShortcut(QKeySequence(Qt::Key_H), this);
    connect(shortcutDefect, &QShortcut::activated, this, &MainWindow::onCaptureDefectClicked);

    // Sensör tetikleyince otomatik fotoğraf çekme hedefi seçenekleri
    ui->cmbAutoCaptureTarget->addItem(QStringLiteral("Sensör Tetikleyince: Otomatik Çek (test_tetik)"), QStringLiteral("test_tetik"));
    ui->cmbAutoCaptureTarget->addItem(QStringLiteral("Sensör Tetikleyince: Sağlam Klasörüne Kaydet"), QStringLiteral("saglam"));
    ui->cmbAutoCaptureTarget->addItem(QStringLiteral("Sensör Tetikleyince: Hatalı Klasörüne Kaydet"), QStringLiteral("hatali"));
    ui->cmbAutoCaptureTarget->addItem(QStringLiteral("Sensör Tetikleyince: Sadece Yapay Zeka (Kaydetme)"), QString());

    m_captureDelayTimer->setSingleShot(true);
    connect(m_captureDelayTimer, &QTimer::timeout, this, &MainWindow::onSensorDelayedCapture);

    // Mevcut klasördeki fotoğraf sayılarını yükle
    const QString root = datasetRootPath();
    m_goodSavedCount = QDir(root + QStringLiteral("/saglam")).entryList({QStringLiteral("*.jpg")}, QDir::Files).size();
    m_defectSavedCount = QDir(root + QStringLiteral("/hatali")).entryList({QStringLiteral("*.jpg")}, QDir::Files).size();
    m_autoSavedCount = QDir(root + QStringLiteral("/test_tetik")).entryList({QStringLiteral("*.jpg")}, QDir::Files).size();
    updateDatasetCountersUI();

    // Başlangıç durumlarını hazırla
    refreshSerialPorts();
    updateCountersUI();

    // Yapay zeka modelini yükle. Yüklenirse varsayılan mod "Sadece Yapay Zeka" olur (fotoğraf biriktirmez).
    loadAiModel();
    if (m_aiReady) {
        ui->cmbAutoCaptureTarget->setCurrentIndex(3);
    }

    // İlk açılışta görsel akışları hazırla
    QTimer::singleShot(50, this, [this]() {
        renderVisionFeeds(m_currentDefectState);
    });
}

MainWindow::~MainWindow()
{
    if (kameraTimer->isActive()) {
        kameraTimer->stop();
    }
    if (cap.isOpened()) {
        cap.release();
    }
    if (m_serialPort->isOpen()) {
        m_serialPort->close();
    }
    delete ui;
}

bool MainWindow::kamerayiAc(int cameraIndex)
{
    if (kameraTimer->isActive()) {
        kameraTimer->stop();
    }
    if (cap.isOpened()) {
        cap.release();
    }
    m_emptyFrameCount = 0;

    // Simülasyon modu seçildiyse fiziksel kamerayı kapat
    if (cameraIndex < 0) {
        ui->lblCameraHwStatus->setText(QStringLiteral("Simülasyon Modu"));
        ui->lblCameraHwStatus->setStyleSheet(QStringLiteral("color: #38bdf8; font-size: 12px; font-weight: bold;"));
        ui->lblCameraStatus->setText(QStringLiteral("● SIM | 1920 x 1080 | Yapay Zeka Simülasyon Akışı"));
        renderVisionFeeds(m_currentDefectState);
        return false;
    }

    // Harici USB kamerayı önce DirectShow (CAP_DSHOW), açılmazsa varsayılan sürücü (CAP_ANY) ile aç
    bool opened = cap.open(cameraIndex, cv::CAP_DSHOW);
    if (!opened) {
        opened = cap.open(cameraIndex, cv::CAP_ANY);
    }

    if (opened && cap.isOpened()) {
        // MJPG FourCC elle hesaplanır: cv::VideoWriter::fourcc MinGW->MSVC dll köprüsünde yok.
        const int mjpg = static_cast<int>('M')
                         | (static_cast<int>('J') << 8)
                         | (static_cast<int>('P') << 16)
                         | (static_cast<int>('G') << 24);
        // Bazı DirectShow sürücüleri FOURCC'yi yalnızca çözünürlükten önce, bazıları sonra kabul ediyor:
        // ikisi de denenir. MJPG olmazsa (sıkıştırılmamış YUY2) USB 2.0 1280x720'de ~10 FPS'te kalır.
        cap.set(cv::CAP_PROP_FOURCC, mjpg);
        cap.set(cv::CAP_PROP_FRAME_WIDTH, 1280);
        cap.set(cv::CAP_PROP_FRAME_HEIGHT, 720);
        cap.set(cv::CAP_PROP_FOURCC, mjpg);
        cap.set(cv::CAP_PROP_FPS, 30);
        cap.set(cv::CAP_PROP_BUFFERSIZE, 1);

        // Otomatik pozlamayı kapatıp slider'daki pozlamayı HER açılışta uygula.
        // (Otomatik pozlamada kamera loş ışıkta pozlamayı uzatıyor ve ilaç kırmızı iz gibi çıkıyordu.)
        // 0.25 = manuel mod; DirectShow bu özelliği yok sayarsa, EXPOSURE ayarı zaten manuel moda geçirir.
        cap.set(cv::CAP_PROP_AUTO_EXPOSURE, 0.25);
        cap.set(cv::CAP_PROP_EXPOSURE, ui->sliderExposure->value());
        // Parlaklık yalnızca varsayılandan (50) farklıysa uygulanır
        if (ui->sliderBrightness->value() != 50) {
            cap.set(cv::CAP_PROP_BRIGHTNESS, ui->sliderBrightness->value());
        }

        // Kameranın gerçekten kullandığı görüntü formatı (MJPG / YUY2 ...)
        auto readCodec = [this]() {
            const int fcc = static_cast<int>(cap.get(cv::CAP_PROP_FOURCC));
            QString s;
            for (int k = 0; k < 4; ++k) {
                const char c = static_cast<char>((fcc >> (8 * k)) & 0xFF);
                s += (c >= 32 && c < 127) ? QLatin1Char(c) : QLatin1Char('?');
            }
            return s;
        };
        QString codec = readCodec();

        // MJPG kabul edilmediyse (AselsanNet AC-1080 DirectShow'da YUY2 veriyor) 1280x720 ~10 FPS'te kalır:
        // hızlı akan ilacı yakalamak için 640x480'e düş (YUY2 ile 30 FPS). YOLO zaten 640 px girdiyle çalışır.
        if (codec != QStringLiteral("MJPG")) {
            cap.set(cv::CAP_PROP_FRAME_WIDTH, 640);
            cap.set(cv::CAP_PROP_FRAME_HEIGHT, 480);
            cap.set(cv::CAP_PROP_FPS, 30);
            cap.set(cv::CAP_PROP_BUFFERSIZE, 1);
            // Bazı sürücüler format değişince pozlamayı sıfırlar: tekrar uygula
            cap.set(cv::CAP_PROP_AUTO_EXPOSURE, 0.25);
            cap.set(cv::CAP_PROP_EXPOSURE, ui->sliderExposure->value());
            if (ui->sliderBrightness->value() != 50) {
                cap.set(cv::CAP_PROP_BRIGHTNESS, ui->sliderBrightness->value());
            }
            codec = readCodec();
        }

        const int realW = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
        const int realH = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));

        ui->lblCameraHwStatus->setText(QStringLiteral("Bağlı (Kamera #%1)").arg(cameraIndex));
        ui->lblCameraHwStatus->setStyleSheet(QStringLiteral("color: #4ade80; font-size: 12px; font-weight: bold;"));
        // FPS etiketi, kameranın istenen değeri değil GERÇEKTE verdiği kare hızıdır (her saniye ölçülür)
        m_cameraStatusBase = QStringLiteral("● LIVE | Kamera #%1 | %2 x %3 | %4")
                                 .arg(cameraIndex).arg(realW).arg(realH).arg(codec);
        ui->lblCameraStatus->setText(m_cameraStatusBase + QStringLiteral(" | FPS ölçülüyor..."));
        m_fpsFrames = 0;
        m_fpsClock.invalidate();
        // Okuma (cap >> frame) yeni kare gelene kadar bekler; kısa aralık hiçbir kareyi kaçırmamayı sağlar
        kameraTimer->start(10);
        return true;
    }

    ui->lblCameraHwStatus->setText(QStringLiteral("Kamera #%1 Bulunamadı").arg(cameraIndex));
    ui->lblCameraHwStatus->setStyleSheet(QStringLiteral("color: #fbbf24; font-size: 12px; font-weight: bold;"));
    ui->lblCameraStatus->setText(QStringLiteral("● UYARI | Kamera #%1 Açılamadı (Simülasyon Aktif)").arg(cameraIndex));
    renderVisionFeeds(m_currentDefectState);
    return false;
}

void MainWindow::onCameraSelectionChanged(int comboIndex)
{
    if (comboIndex < 0) {
        return;
    }
    const int cameraIndex = ui->cmbCamera->itemData(comboIndex).toInt();
    kamerayiAc(cameraIndex);
}

void MainWindow::kameraKaresiniGuncelle()
{
    if (!cap.isOpened()) {
        return;
    }

    cv::Mat frame;
    cap >> frame;
    if (frame.empty()) {
        // Kamera ilk açıldığında ısınma süresince birkaç boş kare dönebilir;
        // yalnızca art arda 200 deneme (10 ms aralıkla ~2+ saniye) boş gelirse bağlantının koptuğuna karar ver.
        m_emptyFrameCount++;
        if (m_emptyFrameCount > 200) {
            kameraTimer->stop();
            cap.release();
            ui->lblCameraHwStatus->setText(QStringLiteral("Bağlantı Koptu! (Fail-Safe)"));
            ui->lblCameraHwStatus->setStyleSheet(QStringLiteral("color: #f87171; font-size: 12px; font-weight: bold;"));
            renderVisionFeeds(m_currentDefectState);
        }
        return;
    }

    m_emptyFrameCount = 0;

    cv::Mat rgbFrame;
    cv::cvtColor(frame, rgbFrame, cv::COLOR_BGR2RGB);

    const QImage qimg(rgbFrame.data,
                      rgbFrame.cols,
                      rgbFrame.rows,
                      static_cast<int>(rgbFrame.step.p[0]),
                      QImage::Format_RGB888);

    m_lastCameraImage = qimg.copy();

    if (m_burstActive) {
        evaluateBurstFrame(m_lastCameraImage);
    }

    // Gerçek kare hızını ölç ve her saniye etikette göster
    if (!m_fpsClock.isValid()) {
        m_fpsClock.start();
        m_fpsFrames = 0;
    } else {
        m_fpsFrames++;
        const qint64 elapsed = m_fpsClock.elapsed();
        if (elapsed >= 1000) {
            const double fps = m_fpsFrames * 1000.0 / static_cast<double>(elapsed);
            ui->lblCameraStatus->setText(m_cameraStatusBase
                                         + QStringLiteral(" | %1 FPS%2")
                                               .arg(fps, 0, 'f', 1)
                                               .arg(fps < 20.0 ? QStringLiteral(" ⚠ YAVAŞ") : QString()));
            m_fpsFrames = 0;
            m_fpsClock.restart();
        }
    }

    // Canlı önizleme için hızlı ölçekleme (her karede yumuşak ölçekleme UI'ı yavaşlatıp kare kaçırtıyordu)
    ui->lblCameraFeed->setPixmap(
        QPixmap::fromImage(qimg).scaled(
            ui->lblCameraFeed->size(),
            Qt::KeepAspectRatio,
            Qt::FastTransformation));
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    renderVisionFeeds(m_currentDefectState);
}

void MainWindow::updateDateTime()
{
    const QString nowStr = QDateTime::currentDateTime().toString(QStringLiteral("dd.MM.yyyy | HH:mm:ss"));
    ui->lblDateTime->setText(nowStr);
}

void MainWindow::refreshSerialPorts()
{
    const QString currentSelection = ui->cmbComPort->currentText();
    ui->cmbComPort->clear();

    const QList<QSerialPortInfo> ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : ports) {
        QString label = info.portName();
        if (!info.description().isEmpty()) {
            label += QStringLiteral(" (%1)").arg(info.description());
        }
        ui->cmbComPort->addItem(label, info.portName());
    }

    if (ui->cmbComPort->count() == 0) {
        ui->cmbComPort->addItem(QStringLiteral("Port Bulunamadı"), QString());
    } else {
        int idx = ui->cmbComPort->findText(currentSelection);
        if (idx >= 0) {
            ui->cmbComPort->setCurrentIndex(idx);
        }
    }
}

void MainWindow::toggleSerialConnection()
{
    if (m_serialPort->isOpen()) {
        m_serialPort->close();
        ui->btnConnectSerial->setText(QStringLiteral("Bağlan"));
        ui->btnConnectSerial->setStyleSheet(QStringLiteral(
            "background-color: #0284c7; border: 1px solid #38bdf8; color: #ffffff;"));
        ui->lblArduinoStatus->setText(QStringLiteral("Bağlı Değil"));
        ui->lblArduinoStatus->setStyleSheet(QStringLiteral("color: #f87171; font-size: 12px; font-weight: bold;"));
        ui->cmbComPort->setEnabled(true);
        ui->btnRefreshPorts->setEnabled(true);
        return;
    }

    QString portName = ui->cmbComPort->currentData().toString();
    if (portName.isEmpty()) {
        const QString rawText = ui->cmbComPort->currentText().trimmed();
        if (!rawText.isEmpty() && rawText != QStringLiteral("Port Bulunamadı")) {
            portName = rawText.section(QLatin1Char(' '), 0, 0);
        }
    }

    if (portName.isEmpty()) {
        QMessageBox::warning(this,
                             QStringLiteral("Seri Port Uyarısı"),
                             QStringLiteral("Bağlanılacak geçerli bir COM port bulunamadı.\nLütfen Arduino bağlantısını kontrol edip 'Yenile' butonuna basın."));
        return;
    }

    m_serialPort->setPortName(portName);
    m_serialPort->setBaudRate(QSerialPort::Baud9600);
    m_serialPort->setDataBits(QSerialPort::Data8);
    m_serialPort->setParity(QSerialPort::NoParity);
    m_serialPort->setStopBits(QSerialPort::OneStop);
    m_serialPort->setFlowControl(QSerialPort::NoFlowControl);

    if (m_serialPort->open(QIODevice::ReadWrite)) {
        m_serialBuffer.clear();
        ui->btnConnectSerial->setText(QStringLiteral("Bağlantıyı Kes"));
        ui->btnConnectSerial->setStyleSheet(QStringLiteral(
            "background-color: #dc2626; border: 1px solid #ef4444; color: #ffffff;"));
        ui->lblArduinoStatus->setText(QStringLiteral("Bağlı (%1)").arg(portName));
        ui->lblArduinoStatus->setStyleSheet(QStringLiteral("color: #4ade80; font-size: 12px; font-weight: bold;"));
        ui->cmbComPort->setEnabled(false);
        ui->btnRefreshPorts->setEnabled(false);
    } else {
        ui->lblArduinoStatus->setText(QStringLiteral("Bağlı Değil"));
        ui->lblArduinoStatus->setStyleSheet(QStringLiteral("color: #f87171; font-size: 12px; font-weight: bold;"));
        QMessageBox::critical(this,
                              QStringLiteral("Bağlantı Hatası"),
                              QStringLiteral("%1 portuna bağlanılamadı:\n%2").arg(portName, m_serialPort->errorString()));
    }
}

void MainWindow::readSerialData()
{
    m_serialBuffer.append(m_serialPort->readAll());

    while (m_serialBuffer.contains('\n')) {
        const int newlineIndex = m_serialBuffer.indexOf('\n');
        const QByteArray rawLine = m_serialBuffer.left(newlineIndex);
        m_serialBuffer.remove(0, newlineIndex + 1);

        const QString line = QString::fromUtf8(rawLine).trimmed();
        if (!line.isEmpty()) {
            processSerialLine(line);
        }
    }
}

void MainWindow::processSerialLine(const QString &line)
{
    const QString upper = line.toUpper();

    if (upper.contains(QStringLiteral("SISTEM_BASLATILDI")) || upper.contains(QStringLiteral("SISTEM_AKTIF"))) {
        ui->lblArduinoStatus->setText(QStringLiteral("Bağlı ve Aktif (%1)").arg(m_serialPort->portName()));
        ui->lblArduinoStatus->setStyleSheet(QStringLiteral("color: #4ade80; font-size: 12px; font-weight: bold;"));
        ui->lblSensorStatus->setText(QStringLiteral("Dinleniyor (Hazır)"));
        ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #38bdf8; font-size: 12px; font-weight: bold;"));
    } else if (upper.contains(QStringLiteral("ACIL_DURDURULDU"))) {
        ui->lblSensorStatus->setText(QStringLiteral("Durduruldu"));
        ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #f87171; font-size: 12px; font-weight: bold;"));
    }

    if (upper.contains(QStringLiteral("KAPSUL_GELDI")) || upper.contains(QStringLiteral("TRIGGER"))) {
        m_triggerCount++;
        ui->lblSensorStatus->setText(QStringLiteral("● TETİKLENDİ! (#%1)").arg(m_triggerCount));
        ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #4ade80; font-size: 13px; font-weight: bold;"));
        m_sensorResetTimer->start(2500);

        // Seri çekim: yapay zeka hazırsa her ilaçta çalışır (karar için), değilse yalnızca
        // bir kayıt klasörü seçiliyse (veri seti toplama) çalışır.
        const QString autoFolder = ui->cmbAutoCaptureTarget->currentData().toString();
        const bool cameraLive = !m_lastCameraImage.isNull() && cap.isOpened();
        if (cameraLive && (m_aiReady || !autoFolder.isEmpty())) {
            startBurstCapture(autoFolder);
        } else {
            const int simLatency = QRandomGenerator::global()->bounded(9, 16);
            ui->lblInferenceSpeed->setText(QStringLiteral("%1 ms").arg(simLatency));
            triggerInspectionSimulation(m_currentDefectState);
        }
    }

    // Arduino'nun komutu uyguladığını bildiren cevaplar: sayaçlar burada artar.
    // Yapay zeka açıkken paneldeki gerçek sonuç, simülasyon görüntüsüyle ezilmez.
    if (upper == QStringLiteral("KABUL") || upper == QStringLiteral("GREEN")
        || upper.contains(QStringLiteral("KABUL")) || upper.contains(QStringLiteral("GREEN"))) {
        m_acceptedCount++;
        updateCountersUI();
        if (!m_aiReady) {
            triggerInspectionSimulation(false);
        }
    } else if (upper == QStringLiteral("RED") || upper.contains(QStringLiteral("RED"))) {
        m_rejectedCount++;
        updateCountersUI();
        if (!m_aiReady) {
            triggerInspectionSimulation(true);
        }
    }
}

void MainWindow::handleSerialError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::ResourceError || error == QSerialPort::PermissionError) {
        if (m_serialPort->isOpen()) {
            m_serialPort->close();
        }
        ui->btnConnectSerial->setText(QStringLiteral("Bağlan"));
        ui->btnConnectSerial->setStyleSheet(QStringLiteral(
            "background-color: #0284c7; border: 1px solid #38bdf8; color: #ffffff;"));
        ui->lblArduinoStatus->setText(QStringLiteral("Bağlı Değil"));
        ui->lblArduinoStatus->setStyleSheet(QStringLiteral("color: #f87171; font-size: 12px; font-weight: bold;"));
        ui->cmbComPort->setEnabled(true);
        ui->btnRefreshPorts->setEnabled(true);
    }
}

void MainWindow::sendSerialCommand(const QString &command)
{
    if (m_serialPort->isOpen() && m_serialPort->isWritable()) {
        QByteArray payload = command.toUtf8();
        if (!payload.endsWith('\n')) {
            payload.append('\n');
        }
        m_serialPort->write(payload);
        m_serialPort->flush();
    }
}

void MainWindow::updateCountersUI()
{
    ui->lblAcceptedCount->setText(QString::number(m_acceptedCount));
    ui->lblRejectedCount->setText(QString::number(m_rejectedCount));

    const int total = m_acceptedCount + m_rejectedCount;
    double errorRate = 0.0;
    if (total > 0) {
        errorRate = (static_cast<double>(m_rejectedCount) / static_cast<double>(total)) * 100.0;
    }

    ui->lblErrorRate->setText(QStringLiteral("%%1").arg(QString::number(errorRate, 'f', 1)));
}

void MainWindow::onStartClicked()
{
    sendSerialCommand(QStringLiteral("S"));
    if (cap.isOpened() && !kameraTimer->isActive()) {
        kameraTimer->start(10);
    }
    ui->btnStart->setText(QStringLiteral("✔ Sistem Çalışıyor (Aktif)"));
    ui->btnStart->setStyleSheet(QStringLiteral(
        "background-color: #15803d; border: 2px solid #4ade80; color: #ffffff; font-weight: bold;"));
    ui->lblSystemStatus->setText(QStringLiteral("● Sistem Aktif"));
    ui->lblSystemStatus->setStyleSheet(QStringLiteral(
        "color: #22c55e; background-color: rgba(34, 197, 94, 0.12); "
        "border: 1px solid rgba(34, 197, 94, 0.4); border-radius: 12px; "
        "padding: 4px 12px; font-size: 12px; font-weight: bold;"));
    ui->lblMotorStatus->setText(QStringLiteral("Çalışıyor"));
    ui->lblMotorStatus->setStyleSheet(QStringLiteral("color: #4ade80; font-size: 12px; font-weight: bold;"));
    ui->lblSensorStatus->setText(QStringLiteral("Dinleniyor (Hazır)"));
    ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #38bdf8; font-size: 12px; font-weight: bold;"));
}

void MainWindow::onEmergencyStopClicked()
{
    sendSerialCommand(QStringLiteral("E"));
    ui->btnStart->setText(QStringLiteral("▶ Başlat"));
    ui->btnStart->setStyleSheet(QString());
    ui->lblSystemStatus->setText(QStringLiteral("● Acil Durduruldu"));
    ui->lblSystemStatus->setStyleSheet(QStringLiteral(
        "color: #ef4444; background-color: rgba(239, 68, 68, 0.15); "
        "border: 1px solid rgba(239, 68, 68, 0.5); border-radius: 12px; "
        "padding: 4px 12px; font-size: 12px; font-weight: bold;"));
    ui->lblMotorStatus->setText(QStringLiteral("Durduruldu (ACİL)"));
    ui->lblMotorStatus->setStyleSheet(QStringLiteral("color: #f87171; font-size: 12px; font-weight: bold;"));
    ui->lblSensorStatus->setText(QStringLiteral("Durduruldu"));
    ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #f87171; font-size: 12px; font-weight: bold;"));
}

void MainWindow::onResetCountersClicked()
{
    m_acceptedCount = 0;
    m_rejectedCount = 0;
    m_triggerCount = 0;
    ui->lblSensorStatus->setText(QStringLiteral("Bekleniyor..."));
    ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #fbbf24; font-size: 12px; font-weight: bold;"));
    updateCountersUI();
}

void MainWindow::onCalibrateClicked()
{
    sendSerialCommand(QStringLiteral("C"));
    ui->sliderServoAngle->blockSignals(true);
    ui->sliderServoAngle->setValue(90);
    ui->sliderServoAngle->blockSignals(false);
    ui->lblServoAngleValue->setText(QStringLiteral("90°"));
    ui->lblMotorStatus->setText(QStringLiteral("Havada Açık (Hazır)"));
    ui->lblMotorStatus->setStyleSheet(QStringLiteral("color: #38bdf8; font-size: 12px; font-weight: bold;"));
}

void MainWindow::onTestAcceptClicked()
{
    sendSerialCommand(QStringLiteral("G"));
    ui->sliderServoAngle->blockSignals(true);
    ui->sliderServoAngle->setValue(90);
    ui->sliderServoAngle->blockSignals(false);
    ui->lblServoAngleValue->setText(QStringLiteral("90°"));
    ui->lblMotorStatus->setText(QStringLiteral("Açık Tutuldu (Kabul)"));
    ui->lblMotorStatus->setStyleSheet(QStringLiteral("color: #4ade80; font-size: 12px; font-weight: bold;"));
    ui->lblSensorStatus->setText(QStringLiteral("Tetiklendi! (Kabul Test)"));
    ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #4ade80; font-size: 12px; font-weight: bold;"));
    m_sensorResetTimer->start(1800);

    if (!m_serialPort->isOpen()) {
        m_acceptedCount++;
        updateCountersUI();
    }
    triggerInspectionSimulation(false);
}

void MainWindow::onTestRejectClicked()
{
    sendSerialCommand(QStringLiteral("R"));
    ui->sliderServoAngle->blockSignals(true);
    ui->sliderServoAngle->setValue(90);
    ui->sliderServoAngle->blockSignals(false);
    ui->lblServoAngleValue->setText(QStringLiteral("90°"));
    ui->lblMotorStatus->setText(QStringLiteral("Bariyer İndi ➔ Kalktı (Red)"));
    ui->lblMotorStatus->setStyleSheet(QStringLiteral("color: #f87171; font-size: 12px; font-weight: bold;"));
    ui->lblSensorStatus->setText(QStringLiteral("Tetiklendi! (Red Test)"));
    ui->lblSensorStatus->setStyleSheet(QStringLiteral("color: #f87171; font-size: 12px; font-weight: bold;"));
    m_sensorResetTimer->start(1800);

    if (!m_serialPort->isOpen()) {
        m_rejectedCount++;
        updateCountersUI();
    }
    triggerInspectionSimulation(true);
}

void MainWindow::onServoAngleChanged(int value)
{
    ui->lblServoAngleValue->setText(QStringLiteral("%1°").arg(value));
    sendSerialCommand(QStringLiteral("A:%1").arg(value));
    ui->lblMotorStatus->setText(QStringLiteral("Canlı Açı: %1°").arg(value));
    ui->lblMotorStatus->setStyleSheet(QStringLiteral("color: #fbbf24; font-size: 12px; font-weight: bold;"));
}

void MainWindow::onBrightnessChanged(int value)
{
    ui->lblBrightnessValue->setText(QString::number(value));
    QSettings(QStringLiteral("CapsuX"), QStringLiteral("CapsuX")).setValue(QStringLiteral("brightness"), value);
    if (cap.isOpened()) {
        cap.set(cv::CAP_PROP_BRIGHTNESS, value);
    } else {
        renderVisionFeeds(m_currentDefectState);
    }
}

void MainWindow::onExposureChanged(int value)
{
    ui->lblExposureValue->setText(QString::number(value));
    QSettings(QStringLiteral("CapsuX"), QStringLiteral("CapsuX")).setValue(QStringLiteral("exposure"), value);
    if (cap.isOpened()) {
        cap.set(cv::CAP_PROP_AUTO_EXPOSURE, 0.25);
        cap.set(cv::CAP_PROP_EXPOSURE, value);
    } else {
        renderVisionFeeds(m_currentDefectState);
    }
}

void MainWindow::onCaptureDelayChanged(int value)
{
    m_captureDelayMs = value;
    ui->lblCaptureDelayValue->setText(QStringLiteral("%1 ms").arg(value));
    QSettings(QStringLiteral("CapsuX"), QStringLiteral("CapsuX")).setValue(QStringLiteral("captureDelayMs"), value);
}

void MainWindow::onCaptureGoodClicked()
{
    saveDatasetSnapshot(QStringLiteral("saglam"), QStringLiteral("saglam"));
}

void MainWindow::onCaptureDefectClicked()
{
    saveDatasetSnapshot(QStringLiteral("hatali"), QStringLiteral("hatali"));
}

void MainWindow::onSensorDelayedCapture()
{
    // Seri çekim penceresi doldu: en iyi kareyi kaydet
    finishBurstCapture();
}

void MainWindow::startBurstCapture(const QString &targetFolder)
{
    // Önceki seri çekim bitmeden yeni ilaç geldiyse önce onu kaydet
    if (m_burstActive) {
        m_captureDelayTimer->stop();
        finishBurstCapture();
    }

    // Pencere, kalibre edilen gecikmenin (ilacın kadraj ortasına geldiği an) etrafında ±350 ms
    constexpr int kHalfWindowMs = 350;
    m_burstTarget = targetFolder;
    m_burstWindowStartMs = qMax(0, m_captureDelayMs - kHalfWindowMs);
    m_burstWindowEndMs = m_captureDelayMs + kHalfWindowMs;
    m_burstBackground = m_lastCameraImage;   // Tetik anındaki boş ray karesi (karşılaştırma için)
    m_burstBestImage = QImage();
    m_burstBestScore = 0.0;
    m_burstBestOffsetMs = 0;
    m_burstFallbackImage = QImage();
    m_burstFallbackOffsetMs = 0;
    m_burstFrameCount = 0;
    m_burstFrames.clear();
    m_burstFrameOffsets.clear();
    m_burstFrameScores.clear();
    m_burstClock.start();
    m_burstActive = true;

    m_captureDelayTimer->start(static_cast<int>(m_burstWindowEndMs) + 40);
}

void MainWindow::evaluateBurstFrame(const QImage &frame)
{
    const qint64 t = m_burstClock.elapsed();
    if (t < m_burstWindowStartMs || t > m_burstWindowEndMs) {
        return;
    }
    m_burstFrameCount++;

    // İlaç hiç algılanamazsa kalibre edilen gecikmeye en yakın kare yedek olarak kaydedilir
    if (m_burstFallbackImage.isNull()
        || qAbs(t - m_captureDelayMs) < qAbs(m_burstFallbackOffsetMs - m_captureDelayMs)) {
        m_burstFallbackImage = frame;
        m_burstFallbackOffsetMs = t;
    }

    const double score = scoreBurstFrame(frame);
    if (m_burstTarget == QStringLiteral("test_tetik")) {
        m_burstFrames.append(frame);
        m_burstFrameOffsets.append(t);
        m_burstFrameScores.append(score);
    }
    if (score > m_burstBestScore) {
        m_burstBestScore = score;
        m_burstBestImage = frame;
        m_burstBestOffsetMs = t;
    }

    // Erken bitiş: ilaç tam görünür hâlde yakalandıysa ve artık kadrajdan çıkıyorsa (kenara değiyor / yok)
    // pencerenin sonunu beklemeden karar ver. Böylece G/R komutu servoya daha erken ulaşır.
    // Kalibrasyon (test_tetik) modunda tüm kareler incelensin diye erken bitirilmez.
    constexpr double kFullyVisibleScore = 1000.0;
    if (m_burstTarget != QStringLiteral("test_tetik")
        && m_burstBestScore >= kFullyVisibleScore
        && score < kFullyVisibleScore
        && t > m_burstBestOffsetMs) {
        finishBurstCapture();
    }
}

double MainWindow::scoreBurstFrame(const QImage &frame) const
{
    // İlaç tek renk (kırmızı), ray gri/siyah. Kare seçimi bu yüzden KIRMIZI piksellere göre yapılır:
    // telefon ışığının parlaması, ışık seviyesinin değişmesi ve el titremesi kırmızı olmadığı için seçimi bozmaz.
    //  - Tetik anındaki (ilaçsız) karede de kırmızı olan pikseller (turuncu servo kablosu vb.) yok sayılır.
    //  - Kırmızı bölge kadrajın sol/sağ kenarına değiyorsa ilaç yarımdır: çok düşük puan alır.
    //  - Tam görünen ilaçlar arasında kadraj ortasına en yakın olan seçilir.
    // OpenCV'ye yeni sembol eklememek için düz C++ ile, 4 pikselde bir örnekleyerek hesaplanır.
    if (frame.format() != QImage::Format_RGB888) {
        return 0.0;
    }
    const bool hasBackground = !m_burstBackground.isNull()
                               && m_burstBackground.size() == frame.size()
                               && m_burstBackground.format() == QImage::Format_RGB888;

    auto isRed = [](const uchar *p) {
        const int r = p[0];
        const int g = p[1];
        const int b = p[2];
        return r >= 90 && r > g + 45 && r > b + 45;
    };

    const int w = frame.width();
    const int h = frame.height();
    constexpr int kStep = 4;
    constexpr int kMinRedSamples = 60;   // ~1000 piksellik kırmızı alan: bundan azı ilaç sayılmaz
    const int edgeMargin = w / 64;       // 1280 px için 20 px

    qint64 redCount = 0;
    double sumX = 0.0;
    int minX = w;
    int maxX = -1;
    for (int y = kStep; y < h - kStep; y += kStep) {
        const uchar *cur = frame.constScanLine(y);
        const uchar *bg = hasBackground ? m_burstBackground.constScanLine(y) : nullptr;
        for (int x = 0; x < w; x += kStep) {
            const int i = x * 3;
            if (!isRed(cur + i)) {
                continue;
            }
            if (bg && isRed(bg + i)) {
                continue;   // ilaç gelmeden önce de kırmızıydı: sabit nesne
            }
            ++redCount;
            sumX += x;
            minX = qMin(minX, x);
            maxX = qMax(maxX, x);
        }
    }

    if (redCount < kMinRedSamples) {
        return 0.0;   // karede ilaç yok
    }

    const double centerX = sumX / static_cast<double>(redCount);
    const double centerDist = qMin(1.0, qAbs(centerX - w / 2.0) / (w / 2.0));   // 0 = tam orta, 1 = kenar
    const bool touchesEdge = (minX <= edgeMargin) || (maxX >= w - 1 - edgeMargin);

    if (touchesEdge) {
        // Yarım ilaç: yalnızca tam görünen hiçbir kare yoksa seçilsin
        return 1.0 + 100.0 * (1.0 - centerDist);
    }
    // Tam görünen ilaç: önce ortaya yakınlık, eşitlikte daha büyük (daha az kesik) kırmızı alan
    return 1000.0 + 1000.0 * (1.0 - centerDist) + qMin<qint64>(redCount, 2000) / 20.0;
}

void MainWindow::finishBurstCapture()
{
    if (!m_burstActive) {
        return;
    }
    m_burstActive = false;
    m_captureDelayTimer->stop();   // erken bitişte zamanlayıcı hâlâ çalışıyor olabilir

    const bool found = !m_burstBestImage.isNull();
    const QImage chosen = found ? m_burstBestImage : m_burstFallbackImage;
    const qint64 offset = found ? m_burstBestOffsetMs : m_burstFallbackOffsetMs;
    const int frameCount = m_burstFrameCount;

    // 1) Önce karar: servo beklemesin diye kayıt/arayüz işlerinden ÖNCE G/R gönderilir
    bool aiDecided = false;
    bool aiAccept = false;
    YoloDetector::Result aiResult;
    qint64 decisionMs = 0;
    if (m_aiReady && !chosen.isNull()) {
        aiResult = decideWithAi(chosen);
        // Yalnızca güveni %80 ve üstü "saglam" GEÇER (veri setinde sağlamların çoğu %80-91, az kesik bir ilaç %65.7 aldı);
        // hatalı, emin olunamayan veya ilaç bulunamayan her
        // durumda güvenlik için reddedilir.
        aiAccept = aiResult.ok && aiResult.found && aiResult.classId == 0 && aiResult.confidence >= 0.80f;
        sendSerialCommand(aiAccept ? QStringLiteral("G") : QStringLiteral("R"));
        decisionMs = m_burstClock.elapsed();
        aiDecided = true;
        if (!m_serialPort->isOpen()) {
            // Arduino bağlı değilse "KABUL/RED" cevabı gelmez: sayaçları burada artır
            aiAccept ? m_acceptedCount++ : m_rejectedCount++;
            updateCountersUI();
        }
    }

    // Kalibrasyon modunda son seri çekimin tüm karelerini incelemek için yaz (eski içerik silinir).
    // Dosya adı: sıra_+ofset(ms)_puan[_SECILEN].jpg
    if (!m_burstFrames.isEmpty()) {
        const QString debugPath = datasetRootPath() + QStringLiteral("/_seri_son");
        QDir debugDir(debugPath);
        debugDir.mkpath(QStringLiteral("."));
        const QStringList oldFiles = debugDir.entryList({QStringLiteral("*.jpg")}, QDir::Files);
        for (const QString &f : oldFiles) {
            debugDir.remove(f);
        }
        for (int k = 0; k < m_burstFrames.size(); ++k) {
            const bool isChosen = (m_burstFrameOffsets[k] == offset);
            const QString name = QStringLiteral("%1_+%2ms_puan%3%4.jpg")
                                     .arg(k + 1, 2, 10, QLatin1Char('0'))
                                     .arg(m_burstFrameOffsets[k], 4, 10, QLatin1Char('0'))
                                     .arg(qRound64(m_burstFrameScores[k]))
                                     .arg(isChosen ? QStringLiteral("_SECILEN") : QString());
            m_burstFrames[k].save(debugDir.filePath(name), "JPG", 85);
        }
    }
    m_burstFrames.clear();
    m_burstFrameOffsets.clear();
    m_burstFrameScores.clear();

    m_burstBackground = QImage();
    m_burstBestImage = QImage();
    m_burstFallbackImage = QImage();

    // 2) Kayıt klasörü seçiliyse fotoğrafı veri setine kaydet
    const bool saved = !chosen.isNull() && !m_burstTarget.isEmpty()
                       && saveDatasetSnapshot(m_burstTarget, m_burstTarget, chosen);

    // 3) Yapay zeka sonucunu ekranda göster (kayıt önizlemesinin yerine geçer)
    if (aiDecided) {
        showAiDecision(chosen, aiResult, aiAccept, offset, decisionMs);
        return;
    }
    if (!saved) {
        return;
    }

    // Seçilen karenin tetikten kaç ms sonra geldiğini göster: "Tetik Gecikme" ayarını buna göre ortala
    const QString totals = QStringLiteral("S:%1 | H:%2 | T:%3")
                               .arg(m_goodSavedCount).arg(m_defectSavedCount).arg(m_autoSavedCount);
    if (found) {
        ui->lblAnomalyConfidence->setText(QStringLiteral("En net kare: +%1 ms (%2 kare tarandı) | %3")
                                              .arg(offset).arg(frameCount).arg(totals));
        ui->lblAnomalyConfidence->setStyleSheet(QStringLiteral("color: #38bdf8; font-size: 11px; font-weight: bold;"));
    } else {
        ui->lblAnomalyConfidence->setText(QStringLiteral("İlaç algılanamadı! +%1 ms karesi kaydedildi (%2 kare) | %3")
                                              .arg(offset).arg(frameCount).arg(totals));
        ui->lblAnomalyConfidence->setStyleSheet(QStringLiteral("color: #fbbf24; font-size: 11px; font-weight: bold;"));
    }
}

void MainWindow::loadAiModel()
{
    // onnxruntime.dll ve best.onnx derleme sırasında CapsuX.exe'nin yanına kopyalanır;
    // model orada yoksa proje klasöründeki ai/best.onnx kullanılır.
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString dllPath = appDir + QStringLiteral("/onnxruntime.dll");
    QString modelPath = appDir + QStringLiteral("/best.onnx");
    if (!QFileInfo::exists(modelPath)) {
        modelPath = QFileInfo(datasetRootPath()).dir().filePath(QStringLiteral("ai/best.onnx"));
    }

    m_aiReady = m_detector.load(dllPath, modelPath);
    if (!m_aiReady) {
        ui->lblInferenceSpeed->setText(QStringLiteral("Model yok"));
        ui->lblAnomalyTitle->setText(QStringLiteral("Yapay zeka yüklenemedi (simülasyon modu)"));
        ui->lblAnomalyType->setText(m_detector.lastError());
        return;
    }

    // İlk çalıştırma yavaştır (bellek hazırlığı): ilk ilaç gelmeden boş bir kareyle ısıt
    QImage warmup(640, 480, QImage::Format_RGB888);
    warmup.fill(Qt::black);
    const YoloDetector::Result r = m_detector.detect(warmup);
    ui->lblInferenceSpeed->setText(QStringLiteral("Hazır (%1 ms)").arg(qRound(r.inferenceMs)));
    ui->lblTitleAiAnalysis->setText(QStringLiteral("Yapay Zeka Analizi (YOLOv8n)"));
}

YoloDetector::Result MainWindow::decideWithAi(const QImage &frame)
{
    const YoloDetector::Result r = m_detector.detect(frame);
    ui->lblInferenceSpeed->setText(r.ok ? QStringLiteral("%1 ms").arg(qRound(r.inferenceMs))
                                        : QStringLiteral("Hata"));
    return r;
}

void MainWindow::showAiDecision(const QImage &frame, const YoloDetector::Result &result, bool accept,
                                qint64 frameOffsetMs, qint64 decisionMs)
{
    m_currentDefectState = !accept;
    const QColor color = accept ? QColor(34, 197, 94) : QColor(239, 68, 68);
    const QString confText = QString::number(result.confidence * 100.0, 'f', 1);

    QString title;
    QString detail;
    if (!result.ok) {
        title = QStringLiteral("⚠ Yapay zeka hatası ➔ RED (güvenlik)");
        detail = result.error;
    } else if (!result.found) {
        title = QStringLiteral("⚠ İlaç tanınamadı ➔ RED (güvenlik)");
        detail = QStringLiteral("Karede ilaç bulunamadı");
    } else if (accept) {
        title = QStringLiteral("✔ SAĞLAM İLAÇ ➔ GEÇTİ (G)");
        detail = QStringLiteral("Sınıf: sağlam | Kare: tetikten +%1 ms").arg(frameOffsetMs);
    } else if (result.classId == 1) {
        title = QStringLiteral("⚠ HATALI İLAÇ ➔ REDDEDİLDİ (R)");
        detail = QStringLiteral("Sınıf: hatalı | Kare: tetikten +%1 ms").arg(frameOffsetMs);
    } else {
        title = QStringLiteral("⚠ Emin olunamadı ➔ RED (güvenlik)");
        detail = QStringLiteral("Sağlam ama güven %80 altında (kesik olabilir) | Kare: +%1 ms").arg(frameOffsetMs);
    }

    ui->lblTitleAiAnalysis->setText(QStringLiteral("Yapay Zeka Analizi (YOLOv8n)"));
    ui->frameAnomalyAlert->setStyleSheet(accept
        ? QStringLiteral("QFrame#frameAnomalyAlert { background-color: rgba(34, 197, 94, 0.14); border: 1px solid rgba(34, 197, 94, 0.5); border-radius: 6px; }")
        : QStringLiteral("QFrame#frameAnomalyAlert { background-color: rgba(239, 68, 68, 0.14); border: 1px solid rgba(239, 68, 68, 0.5); border-radius: 6px; }"));
    ui->lblAnomalyTitle->setText(title);
    ui->lblAnomalyTitle->setStyleSheet(accept
        ? QStringLiteral("color: #4ade80; font-size: 13px; font-weight: bold;")
        : QStringLiteral("color: #f87171; font-size: 13px; font-weight: bold;"));
    ui->lblAnomalyType->setText(detail);
    ui->lblAnomalyConfidence->setText(QStringLiteral("Güven: %%1 | Karar: tetikten +%2 ms sonra")
                                          .arg(confText).arg(decisionMs));
    ui->lblAnomalyConfidence->setStyleSheet(accept
        ? QStringLiteral("color: #86efac; font-size: 12px; font-weight: bold;")
        : QStringLiteral("color: #fca5a5; font-size: 12px; font-weight: bold;"));

    // Analiz edilen kareyi, modelin bulduğu kutu ve etiketiyle önizlemede göster
    QImage annotated = frame.convertToFormat(QImage::Format_RGB32);
    if (result.ok && result.found && !result.box.isEmpty()) {
        QPainter p(&annotated);
        p.setRenderHint(QPainter::Antialiasing, true);
        const int penW = qMax(2, annotated.width() / 320);
        p.setPen(QPen(color, penW));
        p.setBrush(Qt::NoBrush);
        p.drawRect(result.box);

        QFont font(QStringLiteral("Segoe UI"), qMax(10, annotated.width() / 50), QFont::Bold);
        p.setFont(font);
        const QString tag = QStringLiteral("%1 %2%").arg(YoloDetector::className(result.classId).toUpper(), confText);
        const QRectF textRect = p.fontMetrics().boundingRect(tag).adjusted(-6, -3, 6, 3);
        QRectF labelRect(result.box.left(), result.box.top() - textRect.height(), textRect.width(), textRect.height());
        if (labelRect.top() < 0) {
            labelRect.moveTop(result.box.bottom());
        }
        p.fillRect(labelRect, color);
        p.setPen(Qt::white);
        p.drawText(labelRect, Qt::AlignCenter, tag);
    }
    m_lastCapturedPreview = annotated;
    renderVisionFeeds(!accept);
}

QString MainWindow::datasetRootPath() const
{
    // CapsuX proje kök dizinini bul (qt/build/... içinden 3 seviye yukarı veya doğrudan mevcut dizin)
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 4; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral("baslat.bat")))
            || QFileInfo::exists(dir.filePath(QStringLiteral("qt/CMakeLists.txt")))) {
            return dir.filePath(QStringLiteral("dataset"));
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    return QCoreApplication::applicationDirPath() + QStringLiteral("/dataset");
}

void MainWindow::updateDatasetCountersUI()
{
    ui->btnCaptureGood->setText(QStringLiteral("📸 Sağlam Çek [S] (%1)").arg(m_goodSavedCount));
    ui->btnCaptureDefect->setText(QStringLiteral("📸 Hatalı Çek [H] (%1)").arg(m_defectSavedCount));
}

bool MainWindow::saveDatasetSnapshot(const QString &categoryFolder, const QString &labelPrefix,
                                     const QImage &image)
{
    // image verilmezse (S/H tuşları) o anki canlı kare kaydedilir
    const QImage snapshot = image.isNull() ? m_lastCameraImage : image;
    if (snapshot.isNull()) {
        QMessageBox::warning(this,
                             QStringLiteral("Kamera Görüntüsü Yok"),
                             QStringLiteral("Kameradan henüz canlı kare alınamadı.\nLütfen üst kutudan kameranın bağlı ve LIVE olduğundan emin olun."));
        return false;
    }

    const QString folderPath = datasetRootPath() + QLatin1Char('/') + categoryFolder;
    QDir().mkpath(folderPath);

    int currentIdx = 1;
    if (categoryFolder == QStringLiteral("saglam")) {
        currentIdx = ++m_goodSavedCount;
    } else if (categoryFolder == QStringLiteral("hatali")) {
        currentIdx = ++m_defectSavedCount;
    } else {
        currentIdx = ++m_autoSavedCount;
    }

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HHmmss_zzz"));
    const QString fileName = QStringLiteral("%1_%2_%3.jpg")
                                 .arg(labelPrefix)
                                 .arg(currentIdx, 4, 10, QLatin1Char('0'))
                                 .arg(stamp);
    const QString fullPath = folderPath + QLatin1Char('/') + fileName;

    if (!snapshot.save(fullPath, "JPG", 95)) {
        return false;
    }

    m_lastCapturedPreview = snapshot;
    updateDatasetCountersUI();

    ui->lblTitleAiAnalysis->setText(QStringLiteral("Son Çekilen Fotoğraf (Önizleme)"));
    const bool isDef = (categoryFolder == QStringLiteral("hatali"));
    ui->frameAnomalyAlert->setStyleSheet(isDef
        ? QStringLiteral("QFrame#frameAnomalyAlert { background-color: rgba(239, 68, 68, 0.14); border: 1px solid rgba(239, 68, 68, 0.5); border-radius: 6px; }")
        : QStringLiteral("QFrame#frameAnomalyAlert { background-color: rgba(34, 197, 94, 0.14); border: 1px solid rgba(34, 197, 94, 0.5); border-radius: 6px; }"));
    ui->lblAnomalyTitle->setText(QStringLiteral("📸 Fotoğraf Kaydedildi: dataset/%1/").arg(categoryFolder));
    ui->lblAnomalyTitle->setStyleSheet(QStringLiteral("color: #4ade80; font-size: 12px; font-weight: bold;"));
    ui->lblAnomalyType->setText(fileName);
    ui->lblAnomalyConfidence->setText(QStringLiteral("Toplam: S:%1 | H:%2 | T:%3")
                                          .arg(m_goodSavedCount)
                                          .arg(m_defectSavedCount)
                                          .arg(m_autoSavedCount));
    ui->lblAnomalyConfidence->setStyleSheet(QStringLiteral("color: #38bdf8; font-size: 11px; font-weight: bold;"));

    renderVisionFeeds(isDef);
    return true;
}

void MainWindow::triggerInspectionSimulation(bool isDefect)
{
    m_currentDefectState = isDefect;

    if (isDefect) {
        ui->frameAnomalyAlert->setStyleSheet(QStringLiteral(
            "QFrame#frameAnomalyAlert { background-color: rgba(239, 68, 68, 0.12); "
            "border: 1px solid rgba(239, 68, 68, 0.45); border-radius: 6px; }"));
        ui->lblAnomalyTitle->setText(QStringLiteral("⚠ Anomali Tespit Edildi"));
        ui->lblAnomalyTitle->setStyleSheet(QStringLiteral("color: #f87171; font-size: 13px; font-weight: bold;"));
        ui->lblAnomalyType->setText(QStringLiteral("Tür: Çapak / Kırık (Tahmini)"));
        ui->lblAnomalyConfidence->setText(QStringLiteral("Güven Skoru: %96.3"));
        ui->lblAnomalyConfidence->setStyleSheet(QStringLiteral("color: #fca5a5; font-size: 12px; font-weight: bold;"));
    } else {
        ui->frameAnomalyAlert->setStyleSheet(QStringLiteral(
            "QFrame#frameAnomalyAlert { background-color: rgba(34, 197, 94, 0.12); "
            "border: 1px solid rgba(34, 197, 94, 0.45); border-radius: 6px; }"));
        ui->lblAnomalyTitle->setText(QStringLiteral("✔ Kapsül Sağlam (Normal)"));
        ui->lblAnomalyTitle->setStyleSheet(QStringLiteral("color: #4ade80; font-size: 13px; font-weight: bold;"));
        ui->lblAnomalyType->setText(QStringLiteral("Tür: Kusursuz Yüzey"));
        ui->lblAnomalyConfidence->setText(QStringLiteral("Güven Skoru: %99.1"));
        ui->lblAnomalyConfidence->setStyleSheet(QStringLiteral("color: #86efac; font-size: 12px; font-weight: bold;"));
    }

    renderVisionFeeds(isDefect);
}

void MainWindow::renderVisionFeeds(bool isDefect)
{
    const int brightnessOffset = ui->sliderBrightness ? (ui->sliderBrightness->value() - 50) / 3 : 0;

    // 1. Ana Kamera Akışı: Fiziksel kamera açık değilse simülasyon görüntüsünü çiz
    const QSize camSize = ui->lblCameraFeed->size();
    if (!cap.isOpened() && camSize.width() > 20 && camSize.height() > 20) {
        QPixmap camPix(camSize);
        camPix.fill(QColor(7, 12, 21));

        QPainter p(&camPix);
        p.setRenderHint(QPainter::Antialiasing, true);

        p.setPen(QPen(QColor(30, 50, 80, 90), 1, Qt::DotLine));
        const int step = 32;
        for (int x = step; x < camSize.width(); x += step) {
            p.drawLine(x, 0, x, camSize.height());
        }
        for (int y = step; y < camSize.height(); y += step) {
            p.drawLine(0, y, camSize.width(), y);
        }

        const int cx = camSize.width() / 2;
        const int cy = camSize.height() / 2;
        const int capW = qMin(camSize.width() * 55 / 100, 240);
        const int capH = qMin(camSize.height() * 36 / 100, 96);
        const QRect capRect(cx - capW / 2, cy - capH / 2, capW, capH);

        QPainterPath capsulePath;
        capsulePath.addRoundedRect(capRect, capH / 2.0, capH / 2.0);
        p.save();
        p.setClipPath(capsulePath);

        QLinearGradient leftGrad(capRect.left(), capRect.top(), capRect.left(), capRect.bottom());
        leftGrad.setColorAt(0.0, QColor(qBound(0, 56 + brightnessOffset, 255),
                                        qBound(0, 189 + brightnessOffset, 255),
                                        qBound(0, 248 + brightnessOffset, 255)));
        leftGrad.setColorAt(0.5, QColor(qBound(0, 2 + brightnessOffset, 255),
                                        qBound(0, 132 + brightnessOffset, 255),
                                        qBound(0, 199 + brightnessOffset, 255)));
        leftGrad.setColorAt(1.0, QColor(12, 74, 110));
        p.fillRect(QRect(capRect.left(), capRect.top(), capW / 2, capH), leftGrad);

        QLinearGradient rightGrad(capRect.left(), capRect.top(), capRect.left(), capRect.bottom());
        rightGrad.setColorAt(0.0, QColor(qBound(0, 248 + brightnessOffset, 255),
                                         qBound(0, 250 + brightnessOffset, 255),
                                         qBound(0, 252 + brightnessOffset, 255)));
        rightGrad.setColorAt(0.5, QColor(qBound(0, 203 + brightnessOffset, 255),
                                         qBound(0, 213 + brightnessOffset, 255),
                                         qBound(0, 225 + brightnessOffset, 255)));
        rightGrad.setColorAt(1.0, QColor(100, 116, 139));
        p.fillRect(QRect(cx, capRect.top(), capW / 2, capH), rightGrad);

        p.setPen(QPen(QColor(15, 23, 42, 180), 2));
        p.drawLine(cx, capRect.top(), cx, capRect.bottom());

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 70));
        p.drawRoundedRect(capRect.left() + 18, capRect.top() + 10, capW - 36, capH / 5, 6, 6);

        if (isDefect) {
            const int defectX = cx + capW / 6;
            const int defectY = cy - capH / 8;
            p.setPen(QPen(QColor(220, 38, 38), 2.5));
            p.drawLine(defectX - 12, defectY - 8, defectX + 4, defectY + 6);
            p.drawLine(defectX + 4, defectY + 6, defectX + 14, defectY - 3);
            p.setBrush(QColor(239, 68, 68, 90));
            p.drawEllipse(QPoint(defectX, defectY), 16, 12);
        }
        p.restore();

        p.setPen(QPen(QColor(148, 163, 184, 160), 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(capRect, capH / 2.0, capH / 2.0);

        const QRect roiBox = capRect.adjusted(-14, -14, 14, 14);
        const QColor boxColor = isDefect ? QColor(239, 68, 68) : QColor(34, 197, 94);
        p.setPen(QPen(boxColor, 2, Qt::DashLine));
        p.drawRect(roiBox);

        p.setPen(boxColor);
        p.setFont(QFont(QStringLiteral("Segoe UI"), 9, QFont::Bold));
        const QString tagText = isDefect
                                    ? QStringLiteral("DEFECT: CAP_CRACK (96.3%)")
                                    : QStringLiteral("PASS: CAPSULE_OK (99.1%)");
        p.drawText(roiBox.left(), roiBox.top() - 6, tagText);

        p.end();
        ui->lblCameraFeed->setPixmap(camPix);
    }

    // 2. Yapay Zeka Isı Haritası (AI Analysis Heatmap) Görseli
    const QSize heatSize = ui->lblHeatmapFeed->size();
    if (!m_lastCapturedPreview.isNull() && heatSize.width() > 20 && heatSize.height() > 20) {
        // Veri seti çekimi sırasında: son kaydedilen fotoğrafı önizleme olarak göster
        ui->lblHeatmapFeed->setPixmap(QPixmap::fromImage(m_lastCapturedPreview).scaled(
            heatSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        return;
    }
    if (heatSize.width() > 20 && heatSize.height() > 20) {
        QPixmap heatPix(heatSize);
        heatPix.fill(QColor(8, 15, 32));

        QPainter hp(&heatPix);
        hp.setRenderHint(QPainter::Antialiasing, true);

        const int cx = heatSize.width() / 2;
        const int cy = heatSize.height() / 2;
        const int capW = qMin(heatSize.width() * 64 / 100, 210);
        const int capH = qMin(heatSize.height() * 40 / 100, 84);
        const QRect capRect(cx - capW / 2, cy - capH / 2, capW, capH);

        QRadialGradient bgGrad(QPointF(cx, cy), qMax(heatSize.width(), heatSize.height()) * 0.6);
        bgGrad.setColorAt(0.0, QColor(29, 78, 216, 110));
        bgGrad.setColorAt(0.6, QColor(30, 58, 138, 70));
        bgGrad.setColorAt(1.0, QColor(7, 12, 21, 255));
        hp.fillRect(heatPix.rect(), bgGrad);

        QPainterPath capsulePath;
        capsulePath.addRoundedRect(capRect, capH / 2.0, capH / 2.0);
        hp.save();
        hp.setClipPath(capsulePath);

        QLinearGradient baseHeat(capRect.left(), capRect.top(), capRect.right(), capRect.bottom());
        baseHeat.setColorAt(0.0, QColor(37, 99, 235));
        baseHeat.setColorAt(0.5, QColor(16, 185, 129));
        baseHeat.setColorAt(1.0, QColor(29, 78, 216));
        hp.fillRect(capRect, baseHeat);

        if (isDefect) {
            const QPointF hotSpot(cx + capW / 6.0, cy - capH / 10.0);
            QRadialGradient hotGrad(hotSpot, capH * 0.65);
            hotGrad.setColorAt(0.0, QColor(255, 255, 255));
            hotGrad.setColorAt(0.22, QColor(239, 68, 68));
            hotGrad.setColorAt(0.55, QColor(245, 158, 11));
            hotGrad.setColorAt(0.85, QColor(16, 185, 129, 140));
            hotGrad.setColorAt(1.0, QColor(29, 78, 216, 0));
            hp.fillRect(capRect, hotGrad);
        }
        hp.restore();

        hp.setPen(QPen(QColor(125, 211, 252, 150), 1.5));
        hp.setBrush(Qt::NoBrush);
        hp.drawRoundedRect(capRect, capH / 2.0, capH / 2.0);

        if (isDefect) {
            const QPoint hotCenter(cx + capW / 6, cy - capH / 10);
            hp.setPen(QPen(QColor(248, 113, 113), 2, Qt::DotLine));
            hp.drawEllipse(hotCenter, 24, 24);
        }

        hp.end();
        ui->lblHeatmapFeed->setPixmap(heatPix);
    }
}
