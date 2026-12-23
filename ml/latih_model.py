"""Latih model prediksi sisa umur susu (jam). Validasi dikelompokkan per batch."""
import joblib
import numpy as np
import sklearn
from sklearn.ensemble import RandomForestRegressor
from sklearn.metrics import mean_absolute_error
from sklearn.model_selection import GroupKFold, cross_val_predict
from fitur import FITUR, muat, tambah_riwayat

SEED = 42
d = tambah_riwayat(muat())
d = d[d["sisa_umur_jam"] >= 0]
A, B = d[d.periode == "A"], d[d.periode == "B"]


def model_baru():
    return RandomForestRegressor(n_estimators=120, max_depth=10, min_samples_leaf=20,
                                 n_jobs=-1, random_state=SEED)


def lapor(nama, df, pred):
    print(f"{nama}: MAE semua = {mean_absolute_error(df.sisa_umur_jam, pred):.2f} jam")
    for pen, g in df.assign(p=pred).groupby("penyimpanan"):
        pra = g[g.sisa_umur_jam > 0]
        print(f"   {pen:11s} MAE = {mean_absolute_error(pra.sisa_umur_jam, pra.p):.2f} jam "
              f"(rata-rata sisa umur {pra.sisa_umur_jam.mean():.1f} jam, baris sebelum basi)")


# 1. Validasi silang per batch pada periode A (target diubah ke log1p)
pred = np.expm1(cross_val_predict(model_baru(), A[FITUR].values, np.log1p(A.sisa_umur_jam),
                                  groups=A.batch_id, cv=GroupKFold(n_splits=5)))
lapor("Validasi silang per batch (periode A)", A, np.clip(pred, 0, None))

# 2. Latih pada A, uji pada B
m = model_baru().fit(A[FITUR].values, np.log1p(A.sisa_umur_jam))
lapor("Uji periode B", B, np.clip(np.expm1(m.predict(B[FITUR].values)), 0, None))

# 3. Latih ulang pada A dan B, simpan untuk API
final = model_baru().fit(d[FITUR].values, np.log1p(d.sisa_umur_jam))
joblib.dump({"model": final, "fitur": FITUR, "sklearn": sklearn.__version__},
            "../api/model/model_sisa_umur.joblib", compress=3)
print("Tersimpan. Versi scikit-learn:", sklearn.__version__)
