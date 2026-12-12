#pragma once
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

struct Vertex
{
    DirectX::XMFLOAT3 Pos;
    DirectX::XMFLOAT3 Normal;
    DirectX::XMFLOAT4 Color;
};

struct MeshData
{
    std::vector<Vertex> Vertices;
    std::vector<uint32_t> Indices;
};

// Куб со стороной 2*h. 24 вершины (по 4 на грань) для корректных нормалей.
// Грани идут по часовой стрелке, если смотреть снаружи (левосторонняя система).
inline MeshData MakeBox(float h = 1.0f)
{
    using namespace DirectX;
    struct Face { XMFLOAT3 n; XMFLOAT4 color; };
    const Face faces[6] = {
        { {  0,  0,  1 }, { 0.90f, 0.25f, 0.25f, 1 } },
        { {  0,  0, -1 }, { 0.25f, 0.90f, 0.25f, 1 } },
        { {  1,  0,  0 }, { 0.25f, 0.45f, 0.95f, 1 } },
        { { -1,  0,  0 }, { 0.95f, 0.85f, 0.25f, 1 } },
        { {  0,  1,  0 }, { 0.80f, 0.35f, 0.90f, 1 } },
        { {  0, -1,  0 }, { 0.25f, 0.85f, 0.85f, 1 } },
    };
    const float su[4] = { -1, -1,  1,  1 };
    const float sv[4] = { -1,  1,  1, -1 };

    MeshData m;
    for (const Face& f : faces)
    {
        // u - любой вектор, перпендикулярный n; v = u x n
        XMFLOAT3 u = (std::fabs(f.n.y) > 0.5f) ? XMFLOAT3(1, 0, 0) : XMFLOAT3(0, 1, 0);
        XMFLOAT3 v = { u.y * f.n.z - u.z * f.n.y,
                       u.z * f.n.x - u.x * f.n.z,
                       u.x * f.n.y - u.y * f.n.x };
        uint32_t base = static_cast<uint32_t>(m.Vertices.size());
        for (int i = 0; i < 4; ++i)
        {
            Vertex vert;
            vert.Pos = { (f.n.x + u.x * su[i] + v.x * sv[i]) * h,
                         (f.n.y + u.y * su[i] + v.y * sv[i]) * h,
                         (f.n.z + u.z * su[i] + v.z * sv[i]) * h };
            vert.Normal = f.n;
            vert.Color = f.color;
            m.Vertices.push_back(vert);
        }
        const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
        for (uint32_t i : idx) m.Indices.push_back(base + i);
    }
    return m;
}

// Простой загрузчик .obj (v, vn, f; полигоны триангулируются веером).
// Модель центрируется и масштабируется в куб [-1; 1]. Если нормалей нет - считаются сглаженные.
inline bool LoadObj(const std::wstring& path, MeshData& out)
{
    using namespace DirectX;
    std::ifstream file(path);
    if (!file) return false;

    std::vector<XMFLOAT3> pos, nor;
    std::map<std::tuple<int, int>, uint32_t> cache;
    std::vector<int> posOfVertex;
    bool hasNormals = false;

    auto resolve = [](int i, size_t n) { return i > 0 ? i - 1 : static_cast<int>(n) + i; };

    std::string line;
    while (std::getline(file, line))
    {
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v")
        {
            XMFLOAT3 p; ss >> p.x >> p.y >> p.z; pos.push_back(p);
        }
        else if (tag == "vn")
        {
            XMFLOAT3 n; ss >> n.x >> n.y >> n.z; nor.push_back(n);
        }
        else if (tag == "f")
        {
            std::vector<uint32_t> face;
            std::string tok;
            while (ss >> tok)
            {
                int vi = 0, ni = 0;
                size_t s1 = tok.find('/');
                vi = std::stoi(tok.substr(0, s1));
                if (s1 != std::string::npos)
                {
                    size_t s2 = tok.find('/', s1 + 1);
                    if (s2 != std::string::npos && s2 + 1 < tok.size())
                        ni = std::stoi(tok.substr(s2 + 1));
                }
                int p = resolve(vi, pos.size());
                int n = ni ? resolve(ni, nor.size()) : -1;
                if (p < 0 || p >= static_cast<int>(pos.size())) return false;
                if (n >= static_cast<int>(nor.size())) n = -1;
                if (n >= 0) hasNormals = true;

                auto key = std::make_tuple(p, n);
                auto it = cache.find(key);
                if (it == cache.end())
                {
                    Vertex v;
                    v.Pos = pos[p];
                    v.Normal = n >= 0 ? nor[n] : XMFLOAT3(0, 0, 0);
                    v.Color = { 0.85f, 0.85f, 0.9f, 1.0f };
                    uint32_t id = static_cast<uint32_t>(out.Vertices.size());
                    out.Vertices.push_back(v);
                    it = cache.emplace(key, id).first;
                }
                face.push_back(it->second);
            }
            for (size_t i = 1; i + 1 < face.size(); ++i)
            {
                out.Indices.push_back(face[0]);
                out.Indices.push_back(face[i]);
                out.Indices.push_back(face[i + 1]);
            }
        }
    }
    if (out.Vertices.empty() || out.Indices.empty()) return false;

    // Нормали: вычисляем, если их нет в файле
    if (!hasNormals)
    {
        for (auto& v : out.Vertices) v.Normal = { 0, 0, 0 };
        for (size_t i = 0; i + 2 < out.Indices.size(); i += 3)
        {
            Vertex& a = out.Vertices[out.Indices[i]];
            Vertex& b = out.Vertices[out.Indices[i + 1]];
            Vertex& c = out.Vertices[out.Indices[i + 2]];
            XMVECTOR pa = XMLoadFloat3(&a.Pos), pb = XMLoadFloat3(&b.Pos), pc = XMLoadFloat3(&c.Pos);
            XMVECTOR fn = XMVector3Cross(pb - pa, pc - pa);
            for (Vertex* v : { &a, &b, &c })
            {
                XMVECTOR n = XMLoadFloat3(&v->Normal) + fn;
                XMStoreFloat3(&v->Normal, n);
            }
        }
    }
    for (auto& v : out.Vertices)
    {
        XMVECTOR n = XMVector3Normalize(XMLoadFloat3(&v.Normal));
        XMStoreFloat3(&v.Normal, n);
    }

    // Центрирование и масштаб
    XMFLOAT3 mn = out.Vertices[0].Pos, mx = mn;
    for (auto& v : out.Vertices)
    {
        mn = { std::min(mn.x, v.Pos.x), std::min(mn.y, v.Pos.y), std::min(mn.z, v.Pos.z) };
        mx = { std::max(mx.x, v.Pos.x), std::max(mx.y, v.Pos.y), std::max(mx.z, v.Pos.z) };
    }
    XMFLOAT3 c = { (mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, (mn.z + mx.z) * 0.5f };
    float ext = std::max({ mx.x - mn.x, mx.y - mn.y, mx.z - mn.z });
    float s = ext > 0 ? 2.0f / ext : 1.0f;
    for (auto& v : out.Vertices)
        v.Pos = { (v.Pos.x - c.x) * s, (v.Pos.y - c.y) * s, (v.Pos.z - c.z) * s };
    return true;
}
