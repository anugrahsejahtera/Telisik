#pragma once
// Penerima panggilan balik libdxfrw: menerjemahkan entitas DWG/DXF
// menjadi primitif TELISIK di dalam Dokumen.
#include "dokumen.h"

#include <drw_interface.h>

class PembacaDrw : public DRW_Interface {
public:
    explicit PembacaDrw(Dokumen &dokumen);

    // --- Tabel dan header ---
    void addHeader(const DRW_Header *data) override;
    void addLType(const DRW_LType &) override {}
    void addLayer(const DRW_Layer &data) override;
    void addDimStyle(const DRW_Dimstyle &) override {}
    void addVport(const DRW_Vport &) override {}
    void addTextStyle(const DRW_Textstyle &) override {}
    void addAppId(const DRW_AppId &) override {}

    // --- Blok ---
    void addBlock(const DRW_Block &data) override;
    void setBlock(int) override {}
    void endBlock() override;

    // --- Entitas ---
    void addPoint(const DRW_Point &) override { lewati("POINT"); }
    void addLine(const DRW_Line &data) override;
    void addRay(const DRW_Ray &) override { lewati("RAY"); }
    void addXline(const DRW_Xline &) override { lewati("XLINE"); }
    void addArc(const DRW_Arc &data) override;
    void addCircle(const DRW_Circle &data) override;
    void addEllipse(const DRW_Ellipse &data) override;
    void addLWPolyline(const DRW_LWPolyline &data) override;
    void addPolyline(const DRW_Polyline &data) override;
    void addSpline(const DRW_Spline *data) override;
    void addKnot(const DRW_Entity &) override {}
    void addInsert(const DRW_Insert &data) override;
    void addTrace(const DRW_Trace &data) override;
    void add3dFace(const DRW_3Dface &data) override;
    void addSolid(const DRW_Solid &data) override;
    void addMText(const DRW_MText &data) override;
    void addText(const DRW_Text &data) override;
    void addDimAlign(const DRW_DimAligned *data) override;
    void addDimLinear(const DRW_DimLinear *data) override;
    void addDimRadial(const DRW_DimRadial *data) override;
    void addDimDiametric(const DRW_DimDiametric *data) override;
    void addDimAngular(const DRW_DimAngular *data) override;
    void addDimAngular3P(const DRW_DimAngular3p *data) override;
    void addDimOrdinate(const DRW_DimOrdinate *data) override;
    void addLeader(const DRW_Leader *data) override;
    void addHatch(const DRW_Hatch *data) override;
    void addMLine(const DRW_MLine *data) override;
    void addDimArc(const DRW_DimArc *data) override;
    void addAttDef(const DRW_Attdef &) override { if (!blokAktif) ++urutanEntitas; }
    void addProxyEntity(const DRW_ProxyEntity &) override { lewati("PROXY (ACAD_PROXY_ENTITY)"); }
    void addShape(const DRW_Shape &) override { lewati("SHAPE"); }
    void addOle2Frame(const DRW_Ole2Frame &) override { lewati("OLE2FRAME"); }
    void addUnderlay(const DRW_Underlay *) override { lewati("UNDERLAY (PDF/DGN)"); }
    void addWipeout(const DRW_Wipeout *) override { lewati("WIPEOUT"); }
    void addModelerGeometry(const DRW_ModelerGeometry &) override { lewati("REGION/3DSOLID"); }
    void addMesh(const DRW_Mesh &) override { lewati("MESH"); }
    void addHelix(const DRW_Helix *) override { lewati("HELIX"); }
    void addViewport(const DRW_Viewport &) override { if (!blokAktif) ++urutanEntitas; }
    void addImage(const DRW_Image *) override { lewati("IMAGE"); }
    void linkImage(const DRW_ImageDef *) override {}
    void addComment(const char *) override {}

    // --- Penulisan (tidak dipakai: TELISIK hanya membaca) ---
    void writeHeader(DRW_Header &) override {}
    void writeBlocks() override {}
    void writeBlockRecords() override {}
    void writeEntities() override {}
    void writeLTypes() override {}
    void writeLayers() override {}
    void writeTextstyles() override {}
    void writeVports() override {}
    void writeDimstyles() override {}
    void writeObjects() override {}
    void writeAppId() override {}

private:
    void simpan(Primitif &&p, const DRW_Entity &e, const char *jenis);
    void tambahDimensi(const DRW_Dimension *d);
    void tambahTeks(const DRW_Text &t, bool cerminOcs, const char *jenis);
    void lewati(const char *jenis);

    Dokumen &dok;
    Blok *blokAktif = nullptr;
    long urutanEntitas = 0;          // penghitung entitas tingkat atas (ENTITIES)
    long indeksSisipanTerakhir = -1; // INSERT ruang model terakhir (pemilik ATTRIB)
};

// Jalur glif satu baris teks pada titik (0,0) garis dasar, sumbu Y ke atas,
// tinggi huruf kapital = tinggi (dipakai juga untuk teks buatan TELISIK).
QPainterPath jalurTeksSatuBaris(const QString &teks, double tinggi, double faktorLebar, double *lebarKeluar);
