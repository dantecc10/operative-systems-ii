# Variante CUEP — práctica anterior

Esta carpeta contiene una **práctica anterior** del programa 10: empaquetar el
stack completo de CUEP (backend FastAPI + frontend Next.js + PostgreSQL) en
contenedores con Docker Compose.

**No es la entrega final.** La práctica que se entregó al profesor es la
simple: una imagen con `gcc` que compila y ejecuta uno de los programas de la
materia dentro del contenedor. Esa está en `../contenedor-gcc/` y se documenta
en `reports/programa-10/REPORT.md`.

## Contenido

| Archivo | Para qué sirve |
|---|---|
| `backend.Dockerfile` | imagen de la API: `pip install` de todo `requirements.txt`, migraciones y semillas |
| `frontend.Dockerfile` | imagen de la web: `npm ci` y `next build` |
| `docker-compose.yml` | orquesta `db`, `backend` y `frontend` con healthcheck, volumen y puertos |
| `scripts/importar-dev.sh` | trae por SSH la base `cuep` y el `.env` reales del servidor de desarrollo |
| `scripts/stack.sh` | `up` / `stop` / `start` / `status` / `reset` del stack |
| `scripts/backend-host.sh` | vía de escape: ejecutar solo la API en el host |

La documentación de esta variante (reporte, código numerado, guía de despliegue
y guía de estudio) está en `reports/programa-10/variante-cuep/`.

## Puesta en marcha rápida

```bash
cd programs/program-10/variante-cuep
sudo docker compose config --quiet        # validar
sudo docker compose up --build -d         # levantar
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/docs
```

Los puertos por defecto son **2013** (API), **2014** (web) y **5434** (PostgreSQL),
configurables con `BACK_PORT`, `FRONT_PORT` y `DB_PORT`.
