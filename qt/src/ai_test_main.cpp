// CapsuX yapay zeka testi: best.onnx modelini veri setindeki fotoğraflar üzerinde çalıştırır.
// Kullanım: capsux_ai_test <onnxruntime.dll> <best.onnx> <klasör veya dosya>...
// Klasör adında "saglam" / "hatali" geçiyorsa doğru cevap buna göre sayılır.
#include "yolodetector.h"

#include <QGuiApplication>
#include <QPainter>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QTextStream>

#include <cstdio>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QTextStream out(stdout);
    const QStringList args = app.arguments();
    if (args.size() < 4) {
        out << "Kullanim: capsux_ai_test <onnxruntime.dll> <best.onnx> <klasor|dosya>...\n";
        return 2;
    }

    YoloDetector det;
    if (!det.load(args[1], args[2])) {
        out << "YUKLEME HATASI: " << det.lastError() << "\n";
        return 1;
    }
    out << "Model yuklendi, girdi " << det.inputWidth() << "x" << det.inputHeight() << "\n";

    int total = 0, correct = 0, wrong = 0, notFound = 0;
    double sumMs = 0.0, maxMs = 0.0;
    // satir = gercek (0 saglam, 1 hatali), sutun = tahmin (0 G, 1 R)
    int matrix[2][2] = {{0, 0}, {0, 0}};

    for (int a = 3; a < args.size(); ++a) {
        QFileInfoList files;
        const QFileInfo fi(args[a]);
        if (fi.isDir()) {
            files = QDir(fi.absoluteFilePath()).entryInfoList({"*.jpg", "*.png"}, QDir::Files, QDir::Name);
        } else {
            files << fi;
        }
        for (const QFileInfo &f : files) {
            const QImage img(f.absoluteFilePath());
            const YoloDetector::Result r = det.detect(img);
            if (!r.ok) {
                out << f.fileName() << "  HATA: " << r.error << "\n";
                continue;
            }
            // Uygulamadaki karar kuralı: yalnızca güveni >= %80 "saglam" GEÇER, diğer her şey RED
            const bool accept = r.found && r.classId == 0 && r.confidence >= 0.80f;
            const QString path = f.absoluteFilePath().toLower();
            int truth = -1;
            if (path.contains("/saglam")) truth = 0;
            else if (path.contains("/hatali")) truth = 1;

            const QString saveDir = qEnvironmentVariable("AI_SAVE_DIR");
            if (!saveDir.isEmpty()) {
                QImage ann = img.convertToFormat(QImage::Format_RGB32);
                QPainter p(&ann);
                p.setRenderHint(QPainter::Antialiasing, true);
                const QColor col = accept ? QColor(34, 197, 94) : QColor(239, 68, 68);
                if (r.found) {
                    p.setPen(QPen(col, 3));
                    p.drawRect(r.box);
                }
                QFont font("Segoe UI", 14, QFont::Bold);
                p.setFont(font);
                const QString tag = QString("%1 %2%  ->  %3").arg(YoloDetector::className(r.classId).toUpper(),
                    QString::number(r.confidence * 100.0, 'f', 1), accept ? "GECTI (G)" : "RED (R)");
                QRectF tr = p.fontMetrics().boundingRect(tag).adjusted(-8, -4, 8, 4);
                tr.moveTopLeft(QPointF(10, 10));
                p.fillRect(tr, col);
                p.setPen(Qt::white);
                p.drawText(tr, Qt::AlignCenter, tag);
                p.end();
                QDir().mkpath(saveDir);
                ann.save(saveDir + "/" + f.completeBaseName() + "_ai.jpg", "JPG", 90);
            }
            ++total;
            sumMs += r.inferenceMs;
            maxMs = qMax(maxMs, r.inferenceMs);
            if (!r.found) ++notFound;
            if (truth >= 0) {
                matrix[truth][accept ? 0 : 1]++;
                const bool ok = (truth == 0) == accept;
                ok ? ++correct : ++wrong;
                if (qEnvironmentVariableIsSet("AI_VERBOSE") || !ok || !r.found) {
                    out << (ok ? "  (bulunamadi) " : "  YANLIS ") << f.fileName() << "  gercek="
                        << (truth == 0 ? "saglam" : "hatali") << " tahmin=" << YoloDetector::className(r.classId)
                        << " guven=" << QString::number(r.confidence * 100.0, 'f', 1) << "%\n";
                }
            } else {
                out << f.fileName() << "  " << (accept ? "G" : "R") << "  " << YoloDetector::className(r.classId)
                    << " " << QString::number(r.confidence * 100.0, 'f', 1) << "%  "
                    << QString::number(r.inferenceMs, 'f', 1) << " ms\n";
            }
        }
    }

    out << "\nToplam " << total << " foto | dogru " << correct << " | yanlis " << wrong
        << " | kutu bulunamayan " << notFound << "\n";
    out << "Gercek saglam -> G:" << matrix[0][0] << " R:" << matrix[0][1] << "\n";
    out << "Gercek hatali -> G:" << matrix[1][0] << " R:" << matrix[1][1] << "\n";
    if (total > 0) {
        out << "Ortalama sure " << QString::number(sumMs / total, 'f', 1) << " ms, en yavas "
            << QString::number(maxMs, 'f', 1) << " ms\n";
    }
    return 0;
}
