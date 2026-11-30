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
#    Sí entran: configuración de Alembic, migraciones, app/, semillas con sus
#    plantillas JSON y scripts de mantenimiento.
COPY alembic.ini alembic app seeds scripts ./

# Sin .pyc y con salida sin buffering: logs directos a stdout del contenedor.
ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1

EXPOSE 2013

# Arranque canónico: migrar → sembrar → servir. El && encadenado hace que un
# fallo en Alembic o en las semillas detenga el contenedor.
# Las semillas son idempotentes: si la base ya viene importada del servidor
# pueden chocar con datos existentes. Por eso su fallo no debe tumbar la API;
# las migraciones (alembic) si son bloqueantes.
CMD ["sh", "-c", "alembic upgrade head && (python seeds/load.py || echo '[seeds] omitidas: la base ya tiene datos') && uvicorn app.main:app --host 0.0.0.0 --port 2013"]
