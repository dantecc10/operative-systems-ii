# ---------------------------------------------------------------------------
# CUEP · API (FastAPI) — Programa 10
# La imagen contiene Python 3.12 + pip + TODAS las librerías fijadas en
# requirements.txt. NO se copia el .venv del host: las dependencias se
# instalan DENTRO de la imagen. Los secretos se inyectan como variables de
# entorno (Compose), nunca se escriben en el Dockerfile.
# ---------------------------------------------------------------------------
FROM python:3.12-slim

WORKDIR /app

# 1) Primero SÓLO el manifiesto de dependencias: esta capa se reutiliza desde
#    la caché mientras requirements.txt no cambie.
COPY requirements.txt .

# 2) pip instala cada dependencia dentro de la imagen. --no-cache-dir evita
#    arrastrar los .whl descargados a la capa final.
#    Grupos empaquetados (todos con versión fija == en requirements.txt):
#      · Servidor HTTP / ASGI ............ fastapi, uvicorn[standard]
#      · ORM, migraciones y driver ....... sqlalchemy, alembic, asyncpg
#      · Validación y configuración ...... pydantic, pydantic-settings,
#                                          python-dotenv
#      · Seguridad, tokens y 2FA ......... python-jose[cryptography],
#                                          passlib[bcrypt], bcrypt, slowapi,
#                                          cryptography, pyotp
#      · HTTP, formularios y correo ...... httpx, python-multipart,
#                                          email-validator
#      · PDF, QR, imágenes y archivos .... reportlab, qrcode, pillow,
#                                          openpyxl, jinja2, html2text,
#                                          user-agents, geoip2
#      · Almacenamiento de objetos (R2) .. boto3
#      · Pruebas y lint .................. pytest, pytest-asyncio, ruff
RUN pip install --no-cache-dir -r requirements.txt

# 3) Código de la aplicación. Se copian rutas EXPLÍCITAS en vez de `COPY . .`:
#    el contexto del repo hermano contiene .env (secretos reales) y .venv
#    (dependencias locales); ninguno de los dos debe entrar en la imagen.
#    OJO: al copiar DIRECTORIOS como origen, Docker copia su CONTENIDO, no la
#    carpeta; por eso cada carpeta se copia a su propio destino (./app, ./alembic,
#    ./seeds, ./scripts). Con un solo `COPY ... ./` todo quedaria aplanado en
#    /app y el paquete `app` no existiria.
COPY alembic.ini ./
COPY alembic ./alembic
COPY app ./app
COPY seeds ./seeds
COPY scripts ./scripts

# Sin .pyc y con salida sin buffering: logs directos a stdout del contenedor.
ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    PYTHONPATH=/app

EXPOSE 2013

# Arranque resiliente y con traza:
#  - el log dice en que paso se va (asi se diagnostica sin herramientas);
#  - un fallo en migraciones o semillas NO tumba la API: los pasos van con ';'
#    y solo uvicorn debe seguir vivo.
# Se usa "python -m ..." y no el script de consola porque "python -m" SI anade el
# directorio de trabajo al sys.path (el script de consola /usr/local/bin/uvicorn
# no lo hace, y el paquete 'app' quedaba como ModuleNotFoundError).
# PYTHONPATH=/app lo refuerza por si el cwd cambiara.
CMD ["sh", "-c", "echo [boot] cwd=$(pwd); echo [boot] app=$(ls -d /app/app 2>/dev/null || echo FALTA); echo [boot] python=$(command -v python); echo [boot] db=$(echo $DATABASE_URL | cut -d@ -f2); python -m alembic upgrade head; echo [boot] alembic=$?; python seeds/load.py; echo [boot] seeds=$?; exec python -m uvicorn app.main:app --host 0.0.0.0 --port 2013"]