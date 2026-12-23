// 把 qml/shaders/*.hlsl 編成 Qt Quick 的 .qsb（只含 D3D11/12 用的 DXBC）。
// 為什麼自己寫：Qt 6.9.3 的安裝沒有 Shader Tools 模組（沒有 qsb.exe）。這裡用 Qt 自己的 QShader 序列化，格式一定和執行時相同。
// 用法：shaderbake a.hlsl b.hlsl …   → 旁邊產生 a.frag.qsb …
// .hlsl 開頭的描述：
//   //@ uniforms: vec2 res; vec4 tint; float t;      ← 對應 ShaderEffect 的同名屬性
//   //@ textures: src mask                           ← 對應 ShaderEffect 的同名 Image / ShaderEffectSource
// 程式只要寫 float4 shade(float2 uv)，回傳預乘 alpha 的顏色；qt_Opacity 由外框乘上。
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include <rhi/qshader.h>
#include <private/qshaderdescription_p.h>
#include <d3dcompiler.h>

static QTextStream err(stderr);

struct U { QByteArray type, name; int offset, size; };

static bool bake(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { err << "cannot open " << path << "\n"; return false; }
    const QString src = QString::fromUtf8(f.readAll());
    QList<U> us{ { "mat4", "qt_Matrix", 0, 64 }, { "float", "qt_Opacity", 64, 4 } };
    int off = 68;
    static const QHash<QByteArray, QPair<int, int>> kinds{ { "float", { 4, 4 } }, { "vec2", { 8, 8 } }, { "vec3", { 16, 12 } }, { "vec4", { 16, 16 } } };
    auto line = [&src](const char *key) {
        const auto m = QRegularExpression(QStringLiteral("^//@ %1:(.*)$").arg(QLatin1String(key)), QRegularExpression::MultilineOption).match(src);
        return m.hasMatch() ? m.captured(1).trimmed() : QString();
    };
    for (const QString &d : line("uniforms").split(';', Qt::SkipEmptyParts)) {
        const QStringList p = d.simplified().split(' ');
        if (p.size() != 2 || !kinds.contains(p[0].toLatin1())) { err << path << ": bad uniform '" << d << "'\n"; return false; }
        const auto k = kinds.value(p[0].toLatin1());
        off = (off + k.first - 1) / k.first * k.first;
        us.append({ p[0].toLatin1(), p[1].toLatin1(), off, k.second });
        off += k.second;
    }
    const int size = (off + 15) / 16 * 16;
    const QStringList tex = line("textures").split(' ', Qt::SkipEmptyParts);

    QString code = QStringLiteral("cbuffer buf : register(b0) {\n");
    for (const U &u : us) {
        const QString t = u.type == "mat4" ? QStringLiteral("row_major float4x4") : u.type == "float" ? QStringLiteral("float") : QStringLiteral("float") + QString::fromLatin1(u.type.last(1));
        static const char *comp[] = { "", ".y", ".z", ".w" };
        code += QStringLiteral("  %1 %2 : packoffset(c%3%4);\n").arg(t, QString::fromLatin1(u.name)).arg(u.offset / 16).arg(QLatin1String(comp[(u.offset % 16) / 4]));
    }
    code += "};\n";
    for (int i = 0; i < tex.size(); ++i)
        code += QStringLiteral("Texture2D<float4> %1 : register(t%2);\nSamplerState %1_s : register(s%2);\n").arg(tex[i]).arg(i + 1);
    code += "#line 1\n" + src + "\nfloat4 main(float2 uv : TEXCOORD0) : SV_Target0 { return shade(uv) * qt_Opacity; }\n";

    ID3DBlob *out = nullptr, *msg = nullptr;
    const QByteArray c = code.toUtf8(), name = path.toUtf8();
    const HRESULT hr = D3DCompile(c.constData(), c.size(), name.constData(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &out, &msg);
    if (msg) err << QByteArray(static_cast<const char *>(msg->GetBufferPointer()), int(msg->GetBufferSize()) - 1) << "\n";
    if (FAILED(hr)) return false;

    QShaderDescription desc;
    auto *d = QShaderDescriptionPrivate::get(&desc);
    QShaderDescription::UniformBlock b;
    b.blockName = "buf"; b.structName = "ubuf"; b.size = size; b.binding = 0; b.descriptorSet = 0;
    static const QHash<QByteArray, QShaderDescription::VariableType> types{ { "mat4", QShaderDescription::Mat4 }, { "float", QShaderDescription::Float },
        { "vec2", QShaderDescription::Vec2 }, { "vec3", QShaderDescription::Vec3 }, { "vec4", QShaderDescription::Vec4 } };
    for (const U &u : us) {
        QShaderDescription::BlockVariable v;
        v.name = u.name; v.type = types.value(u.type); v.offset = u.offset; v.size = u.size;
        if (u.type == "mat4") v.matrixStride = 16;
        b.members.append(v);
    }
    d->uniformBlocks.append(b);
    QShader::NativeResourceBindingMap map; map.insert(0, { 0, -1 });
    for (int i = 0; i < tex.size(); ++i) {
        QShaderDescription::InOutVariable v;
        v.name = tex[i].toLatin1(); v.type = QShaderDescription::Sampler2D; v.binding = i + 1; v.descriptorSet = 0;
        d->combinedImageSamplers.append(v);
        map.insert(i + 1, { i + 1, i + 1 });
    }
    QShaderDescription::InOutVariable in; in.name = "qt_TexCoord0"; in.type = QShaderDescription::Vec2; in.location = 0;
    d->inVars.append(in);
    QShaderDescription::InOutVariable o; o.name = "fragColor"; o.type = QShaderDescription::Vec4; o.location = 0;
    d->outVars.append(o);

    QShader s;
    s.setStage(QShader::FragmentStage);
    s.setDescription(desc);
    const QShaderKey key(QShader::DxbcShader, QShaderVersion(50));
    s.setShader(key, QShaderCode(QByteArray(static_cast<const char *>(out->GetBufferPointer()), int(out->GetBufferSize())), "main"));
    s.setResourceBindingMap(key, map);
    const QFileInfo fi(path);
    QFile w(fi.absolutePath() + '/' + fi.completeBaseName() + ".frag.qsb");
    if (!w.open(QIODevice::WriteOnly)) { err << "cannot write " << w.fileName() << "\n"; return false; }
    w.write(s.serialized());
    err << fi.fileName() << " -> " << w.size() << " bytes, block " << size << "\n";
    return true;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    bool ok = argc > 1;
    for (int i = 1; i < argc; ++i) ok = bake(QString::fromLocal8Bit(argv[i])) && ok;
    err.flush();
    return ok ? 0 : 1;
}
