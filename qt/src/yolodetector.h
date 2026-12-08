#ifndef YOLODETECTOR_H
#define YOLODETECTOR_H

#include <QImage>
#include <QLibrary>
#include <QRectF>
#include <QString>

#include <string>

struct OrtApi;
struct OrtEnv;
struct OrtSession;
struct OrtSessionOptions;
struct OrtMemoryInfo;
struct OrtStatus;

// Colab'da eğitilen YOLOv8n modelini (ai/best.onnx) ONNX Runtime ile çalıştırır.
// ONNX Runtime'ın yalnızca C arayüzü kullanılır ve DLL çalışma anında (QLibrary) yüklenir:
// MinGW ile derlenen CapsuX, MSVC ile derlenmiş onnxruntime.dll ile bu sayede güvenle konuşur.
class YoloDetector
{
public:
    struct Result {
        bool ok = false;          // Çıkarım hatasız çalıştı mı
        bool found = false;       // Eşik üstünde bir ilaç kutusu bulundu mu
        int classId = -1;         // 0 = saglam, 1 = hatali
        float confidence = 0.0f;  // En güvenli kutunun skoru (0..1)
        QRectF box;               // Orijinal görüntü koordinatlarında kutu
        double inferenceMs = 0.0; // Ön işleme + model süresi
        QString error;
    };

    YoloDetector();
    ~YoloDetector();
    YoloDetector(const YoloDetector &) = delete;
    YoloDetector &operator=(const YoloDetector &) = delete;

    bool load(const QString &dllPath, const QString &modelPath);
    bool isLoaded() const { return m_session != nullptr; }
    QString lastError() const { return m_lastError; }
    int inputWidth() const { return m_inputW; }
    int inputHeight() const { return m_inputH; }

    Result detect(const QImage &image, float minConfidence = 0.25f);

    static QString className(int classId);

private:
    bool check(OrtStatus *status, const char *what);
    void release();

    QLibrary m_lib;
    const OrtApi *m_api = nullptr;
    OrtEnv *m_env = nullptr;
    OrtSessionOptions *m_options = nullptr;
    OrtSession *m_session = nullptr;
    OrtMemoryInfo *m_memInfo = nullptr;
    std::string m_inputName;
    std::string m_outputName;
    int m_inputW = 640;
    int m_inputH = 640;
    QString m_lastError;
};

#endif // YOLODETECTOR_H
