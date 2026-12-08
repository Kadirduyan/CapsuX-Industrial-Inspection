#include "yolodetector.h"

// MinGW'nin specstrings.h dosyasında ONNX Runtime başlığının kullandığı bazı MSVC (SAL) işaretleri yok.
// Bunlar yalnızca kod analizi içindir, boş tanımlamak güvenlidir.
#ifdef _WIN32
#include <specstrings.h>
#endif
#ifndef _Frees_ptr_opt_
#define _Frees_ptr_opt_
#endif
#ifndef _Outptr_result_maybenull_
#define _Outptr_result_maybenull_
#endif
#ifndef _Outptr_result_buffer_maybenull_
#define _Outptr_result_buffer_maybenull_(X)
#endif
#ifndef _Inout_updates_all_
#define _Inout_updates_all_(X)
#endif
#ifndef _Out_writes_bytes_all_
#define _Out_writes_bytes_all_(X)
#endif
#ifndef _Out_writes_all_
#define _Out_writes_all_(X)
#endif

#include <onnxruntime_c_api.h>

#include <QElapsedTimer>
#include <QFileInfo>

#include <cstring>
#include <vector>

namespace {
using GetApiBaseFn = const OrtApiBase *(ORT_API_CALL *)(void);
}

YoloDetector::YoloDetector() = default;

YoloDetector::~YoloDetector()
{
    release();
}

QString YoloDetector::className(int classId)
{
    switch (classId) {
    case 0: return QStringLiteral("saglam");
    case 1: return QStringLiteral("hatali");
    default: return QStringLiteral("bilinmiyor");
    }
}

bool YoloDetector::check(OrtStatus *status, const char *what)
{
    if (!status) {
        return true;
    }
    m_lastError = QStringLiteral("%1: %2").arg(QString::fromLatin1(what),
                                                QString::fromUtf8(m_api->GetErrorMessage(status)));
    m_api->ReleaseStatus(status);
    return false;
}

void YoloDetector::release()
{
    if (m_api) {
        if (m_memInfo) m_api->ReleaseMemoryInfo(m_memInfo);
        if (m_session) m_api->ReleaseSession(m_session);
        if (m_options) m_api->ReleaseSessionOptions(m_options);
        if (m_env) m_api->ReleaseEnv(m_env);
    }
    m_memInfo = nullptr;
    m_session = nullptr;
    m_options = nullptr;
    m_env = nullptr;
    m_api = nullptr;
    if (m_lib.isLoaded()) {
        m_lib.unload();
    }
}

bool YoloDetector::load(const QString &dllPath, const QString &modelPath)
{
    release();
    m_lastError.clear();

    if (!QFileInfo::exists(modelPath)) {
        m_lastError = QStringLiteral("Model dosyası bulunamadı: %1").arg(modelPath);
        return false;
    }

    // Tam yol ile yükle: Windows'un System32 içindeki eski onnxruntime.dll'i yanlışlıkla alınmasın
    m_lib.setFileName(dllPath);
    if (!m_lib.load()) {
        m_lastError = QStringLiteral("onnxruntime.dll yüklenemedi: %1").arg(m_lib.errorString());
        return false;
    }
    auto getApiBase = reinterpret_cast<GetApiBaseFn>(m_lib.resolve("OrtGetApiBase"));
    if (!getApiBase) {
        m_lastError = QStringLiteral("OrtGetApiBase bulunamadı (yanlış DLL?)");
        m_lib.unload();
        return false;
    }
    m_api = getApiBase()->GetApi(ORT_API_VERSION);
    if (!m_api) {
        m_lastError = QStringLiteral("ONNX Runtime sürümü uyumsuz (API %1 desteklenmiyor)").arg(ORT_API_VERSION);
        m_lib.unload();
        return false;
    }

    if (!check(m_api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "CapsuX", &m_env), "CreateEnv")
        || !check(m_api->CreateSessionOptions(&m_options), "CreateSessionOptions")
        || !check(m_api->SetIntraOpNumThreads(m_options, 4), "SetIntraOpNumThreads")
        || !check(m_api->SetSessionGraphOptimizationLevel(m_options, ORT_ENABLE_ALL), "SetOptimization")) {
        release();
        return false;
    }

    const std::wstring modelW = modelPath.toStdWString();
    if (!check(m_api->CreateSession(m_env, modelW.c_str(), m_options, &m_session), "CreateSession")) {
        release();
        return false;
    }

    OrtAllocator *allocator = nullptr;
    if (!check(m_api->GetAllocatorWithDefaultOptions(&allocator), "GetAllocator")) {
        release();
        return false;
    }
    char *name = nullptr;
    if (!check(m_api->SessionGetInputName(m_session, 0, allocator, &name), "GetInputName")) {
        release();
        return false;
    }
    m_inputName = name;
    allocator->Free(allocator, name);
    name = nullptr;
    if (!check(m_api->SessionGetOutputName(m_session, 0, allocator, &name), "GetOutputName")) {
        release();
        return false;
    }
    m_outputName = name;
    allocator->Free(allocator, name);

    // Girdi boyutunu modelden oku (beklenen: 1x3x640x640)
    OrtTypeInfo *typeInfo = nullptr;
    if (check(m_api->SessionGetInputTypeInfo(m_session, 0, &typeInfo), "GetInputTypeInfo")) {
        const OrtTensorTypeAndShapeInfo *tensorInfo = nullptr;
        size_t dimCount = 0;
        if (check(m_api->CastTypeInfoToTensorInfo(typeInfo, &tensorInfo), "CastTypeInfo")
            && tensorInfo
            && check(m_api->GetDimensionsCount(tensorInfo, &dimCount), "GetDimensionsCount")
            && dimCount == 4) {
            int64_t dims[4] = {0, 0, 0, 0};
            if (check(m_api->GetDimensions(tensorInfo, dims, 4), "GetDimensions")) {
                if (dims[2] > 0) m_inputH = static_cast<int>(dims[2]);
                if (dims[3] > 0) m_inputW = static_cast<int>(dims[3]);
            }
        }
        m_api->ReleaseTypeInfo(typeInfo);
    }
    m_lastError.clear();

    if (!check(m_api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &m_memInfo), "CreateCpuMemoryInfo")) {
        release();
        return false;
    }
    return true;
}

YoloDetector::Result YoloDetector::detect(const QImage &image, float minConfidence)
{
    Result result;
    if (!isLoaded()) {
        result.error = QStringLiteral("Model yüklü değil");
        return result;
    }
    if (image.isNull()) {
        result.error = QStringLiteral("Boş görüntü");
        return result;
    }

    QElapsedTimer timer;
    timer.start();

    // 1) Letterbox: oranı koruyarak 640x640'a sığdır, kenarları gri (114) doldur (Ultralytics ile aynı)
    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    const int srcW = rgb.width();
    const int srcH = rgb.height();
    const double scale = qMin(static_cast<double>(m_inputW) / srcW, static_cast<double>(m_inputH) / srcH);
    const int newW = qMax(1, qRound(srcW * scale));
    const int newH = qMax(1, qRound(srcH * scale));
    const int padX = (m_inputW - newW) / 2;
    const int padY = (m_inputH - newH) / 2;
    const QImage resized = rgb.scaled(newW, newH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    // 2) NCHW float [0,1]
    const size_t plane = static_cast<size_t>(m_inputW) * m_inputH;
    std::vector<float> input(plane * 3, 114.0f / 255.0f);
    float *rPlane = input.data();
    float *gPlane = rPlane + plane;
    float *bPlane = gPlane + plane;
    for (int y = 0; y < newH; ++y) {
        const uchar *line = resized.constScanLine(y);
        const size_t rowBase = static_cast<size_t>(y + padY) * m_inputW + padX;
        for (int x = 0; x < newW; ++x) {
            rPlane[rowBase + x] = line[x * 3 + 0] / 255.0f;
            gPlane[rowBase + x] = line[x * 3 + 1] / 255.0f;
            bPlane[rowBase + x] = line[x * 3 + 2] / 255.0f;
        }
    }

    const int64_t inputShape[4] = {1, 3, m_inputH, m_inputW};
    OrtValue *inputTensor = nullptr;
    if (!check(m_api->CreateTensorWithDataAsOrtValue(m_memInfo, input.data(), input.size() * sizeof(float),
                                                      inputShape, 4, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,
                                                      &inputTensor), "CreateTensor")) {
        result.error = m_lastError;
        return result;
    }

    // 3) Modeli çalıştır
    const char *inputNames[] = {m_inputName.c_str()};
    const char *outputNames[] = {m_outputName.c_str()};
    OrtValue *outputTensor = nullptr;
    const bool ran = check(m_api->Run(m_session, nullptr, inputNames, &inputTensor, 1,
                                      outputNames, 1, &outputTensor), "Run");
    m_api->ReleaseValue(inputTensor);
    if (!ran) {
        result.error = m_lastError;
        return result;
    }

    // 4) Çıktı: [1, 4+sınıf, N] (YOLOv8 varsayılanı) — kutu: cx, cy, w, h; ardından sınıf skorları
    float *out = nullptr;
    OrtTensorTypeAndShapeInfo *shapeInfo = nullptr;
    size_t dimCount = 0;
    int64_t dims[3] = {0, 0, 0};
    bool shapeOk = check(m_api->GetTensorMutableData(outputTensor, reinterpret_cast<void **>(&out)), "GetData")
                   && check(m_api->GetTensorTypeAndShape(outputTensor, &shapeInfo), "GetShape");
    if (shapeOk) {
        shapeOk = check(m_api->GetDimensionsCount(shapeInfo, &dimCount), "GetDimsCount") && dimCount == 3
                  && check(m_api->GetDimensions(shapeInfo, dims, 3), "GetDims");
        m_api->ReleaseTensorTypeAndShapeInfo(shapeInfo);
    }
    if (!shapeOk || !out) {
        m_api->ReleaseValue(outputTensor);
        result.error = m_lastError.isEmpty() ? QStringLiteral("Beklenmeyen model çıktısı") : m_lastError;
        return result;
    }

    // [1, C, N] ise satır = özellik; [1, N, C] ise (devrik) satır = kutu
    const bool transposed = dims[1] > dims[2];
    const int64_t channels = transposed ? dims[2] : dims[1];
    const int64_t boxes = transposed ? dims[1] : dims[2];
    auto at = [&](int64_t c, int64_t n) -> float {
        return transposed ? out[n * channels + c] : out[c * boxes + n];
    };

    float bestScore = 0.0f;
    int64_t bestBox = -1;
    int bestClass = -1;
    for (int64_t n = 0; n < boxes; ++n) {
        for (int64_t c = 4; c < channels; ++c) {
            const float s = at(c, n);
            if (s > bestScore) {
                bestScore = s;
                bestBox = n;
                bestClass = static_cast<int>(c - 4);
            }
        }
    }

    result.ok = true;
    result.confidence = bestScore;
    result.classId = bestClass;
    if (bestBox >= 0) {
        const double cx = (at(0, bestBox) - padX) / scale;
        const double cy = (at(1, bestBox) - padY) / scale;
        const double bw = at(2, bestBox) / scale;
        const double bh = at(3, bestBox) / scale;
        result.box = QRectF(cx - bw / 2.0, cy - bh / 2.0, bw, bh)
                         .intersected(QRectF(0, 0, srcW, srcH));
    }
    result.found = bestBox >= 0 && bestScore >= minConfidence;
    m_api->ReleaseValue(outputTensor);

    result.inferenceMs = timer.nsecsElapsed() / 1.0e6;
    return result;
}
