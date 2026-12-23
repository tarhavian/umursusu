"""Tulis api/requirements.txt dengan versi paket yang sama dengan yang dipakai melatih model."""
import fastapi, joblib, numpy, sklearn
baris = [f"fastapi=={fastapi.__version__}", f"joblib=={joblib.__version__}",
         f"numpy=={numpy.__version__}", f"scikit-learn=={sklearn.__version__}"]
open("../api/requirements.txt", "w").write("\n".join(baris) + "\n")
print("\n".join(baris))
