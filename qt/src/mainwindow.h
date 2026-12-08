#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QTimer>
#include <QByteArray>
#include <QImage>
#include <QElapsedTimer>
#include <opencv2/opencv.hpp>

#include "yolodetector.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void kameraKaresiniGuncelle();
    void onCameraSelectionChanged(int comboIndex);
    void updateDateTime();
    void refreshSerialPorts();
    void toggleSerialConnection();
    void readSerialData();
    void handleSerialError(QSerialPort::SerialPortError error);

    void onStartClicked();
    void onEmergencyStopClicked();
    void onResetCountersClicked();
    void onCalibrateClicked();
    void onTestAcceptClicked();
    void onTestRejectClicked();

    void onBrightnessChanged(int value);
    void onExposureChanged(int value);
    void onServoAngleChanged(int value);
    void onCaptureDelayChanged(int value);
    void onCaptureGoodClicked();
    void onCaptureDefectClicked();
    void onSensorDelayedCapture();

private:
    bool kamerayiAc(int cameraIndex);
    void processSerialLine(const QString &line);
    void sendSerialCommand(const QString &command);
    void updateCountersUI();
    void updateDatasetCountersUI();
    QString datasetRootPath() const;
    bool saveDatasetSnapshot(const QString &categoryFolder, const QString &labelPrefix,
                             const QImage &image = QImage());
    void startBurstCapture(const QString &targetFolder);
    void evaluateBurstFrame(const QImage &frame);
    double scoreBurstFrame(const QImage &frame) const;
    void finishBurstCapture();
    void triggerInspectionSimulation(bool isDefect);
    void renderVisionFeeds(bool isDefect);

    Ui::MainWindow *ui;
    cv::VideoCapture cap;
    QTimer *kameraTimer;
    QSerialPort *m_serialPort;
    QTimer *m_clockTimer;
    QTimer *m_sensorResetTimer;
    QTimer *m_captureDelayTimer;
    QByteArray m_serialBuffer;
    QImage m_lastCameraImage;
    QImage m_lastCapturedPreview;

    int m_acceptedCount;
    int m_rejectedCount;
    int m_triggerCount;
    int m_rejectServoAngle;
    int m_captureDelayMs;
    int m_goodSavedCount;
    int m_defectSavedCount;
    int m_autoSavedCount;
    int m_emptyFrameCount;
    bool m_currentDefectState;

    // Sensör tetikli seri çekim (burst): tetikten sonra bir zaman penceresindeki
    // kareler puanlanır, ilacın en net ve en ortada göründüğü kare kaydedilir.
    bool m_burstActive = false;
    QString m_burstTarget;
    QElapsedTimer m_burstClock;
    qint64 m_burstWindowStartMs = 0;
    qint64 m_burstWindowEndMs = 0;
    QImage m_burstBackground;
    QImage m_burstBestImage;
    double m_burstBestScore = 0.0;
    qint64 m_burstBestOffsetMs = 0;
    QImage m_burstFallbackImage;
    qint64 m_burstFallbackOffsetMs = 0;
    int m_burstFrameCount = 0;
    // Gerçek (ölçülen) kamera kare hızı
    QElapsedTimer m_fpsClock;
    int m_fpsFrames = 0;
    QString m_cameraStatusBase;
    // Kalibrasyon (test_tetik) modunda son seri çekimin tüm kareleri dataset/_seri_son/ klasörüne yazılır
    QList<QImage> m_burstFrames;
    QList<qint64> m_burstFrameOffsets;
    QList<double> m_burstFrameScores;

    // Yapay zeka (YOLOv8n, ai/best.onnx): seçilen kareye bakıp servoya G (geç) / R (reddet) kararı verir
    void loadAiModel();
    YoloDetector::Result decideWithAi(const QImage &frame);
    void showAiDecision(const QImage &frame, const YoloDetector::Result &result, bool accept,
                        qint64 frameOffsetMs, qint64 decisionMs);
    YoloDetector m_detector;
    bool m_aiReady = false;
};

#endif // MAINWINDOW_H
