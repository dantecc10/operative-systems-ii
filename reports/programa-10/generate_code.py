#!/usr/bin/env python3
"""Genera CODE.md con bloques numerados a partir de los archivos reales.

Uso: python3 reports/programa-10/generate_code.py
El prefijo de cada línea es `f"{numero:4d} | "`: al quitarlo se recupera
exactamente el contenido original de cada archivo.
"""

from pathlib import Path

AQUÍ = Path(__file__).resolve().parent
RAÍZ = AQUÍ.parents[1]
PROGRAMA = RAÍZ / "programs" / "program-10"

ARCHIVOS = [
    ("backend.Dockerfile", "text"),
    ("frontend.Dockerfile", "text"),
    ("docker-compose.yml", "text"),
    ("scripts/importar-dev.sh", "bash"),
    ("scripts/stack.sh", "bash"),
    ("scripts/backend-host.sh", "bash"),
]


def bloque(ruta: Path, lenguaje: str) -> str:
    líneas = ruta.read_text(encoding="utf-8").splitlines()
    cuerpo = "\n".join(f"{i:4d} | {line}" for i, line in enumerate(líneas, 1))
    return f"```{lenguaje}\n{cuerpo}\n```"


EXPLICACIONES = r"""
## 2. Instrucciones y claves explicadas

### 2.1 Directivas de los Dockerfiles

**`FROM python:3.12-slim`** (backend.Dockerfile) — Fija la imagen base: sistema operativo Debian slim con el intérprete Python 3.12 y pip ya instalados. Es la primera capa y contiene todo lo que las siguientes necesitan para ejecutar Python. Al ser una imagen oficial con menos paquetes que `python:3.12`, reduce tamaño y superficie de ataque.

**`WORKDIR /app`** (ambos Dockerfiles) — Crea y selecciona `/app` como directorio de trabajo. Todas las rutas relativas posteriores (`COPY`, `RUN`, `CMD`) se resuelven ahí. Es el contenedor del código y de las dependencias instaladas.

**`COPY requirements.txt .`** (backend.Dockerfile) — Copia únicamente el manifiesto de versiones al directorio de trabajo. Se hace antes de copiar el código para que la capa de instalación se reutilice desde caché cuando cambia el código pero no las dependencias.

**`RUN pip install --no-cache-dir -r requirements.txt`** (backend.Dockerfile) — Instala DENTRO de la imagen todas las librerías: FastAPI y Uvicorn (HTTP/ASGI), SQLAlchemy, Alembic y asyncpg (datos), Pydantic y pydantic-settings (validación/configuración), python-jose, passlib, bcrypt, slowapi, cryptography y pyotp (seguridad y 2FA), httpx, python-multipart y email-validator (HTTP/correo), ReportLab, qrcode, pillow, openpyxl, jinja2, html2text, user-agents y geoip2 (PDF, QR, imágenes y archivos), boto3 (R2) y pytest/pytest-asyncio/ruff (pruebas y lint). `--no-cache-dir` evita guardar los paquetes descargados en la capa final. Esta instrucción es el corazón del empaquetado: la imagen ya no necesita el `.venv` del host.

**`COPY alembic.ini ./` + `COPY alembic ./alembic` + `COPY app ./app` + `COPY seeds ./seeds` + `COPY scripts ./scripts`** (backend.Dockerfile) — Copian el código de la aplicación: configuración de Alembic, migraciones, el paquete `app/`, las semillas con sus plantillas JSON y los scripts de mantenimiento. Se enumeran rutas explícitas en lugar de `COPY . .` para no meter en la imagen el `.env` con secretos reales ni el `.venv` local. **Cada carpeta se copia a su propio destino** porque, al copiar un directorio como origen, Docker copia su *contenido* y no la carpeta: con un único `COPY alembic.ini alembic app seeds scripts ./` todo quedaría aplanado en `/app` (sin `/app/app`) y el import del paquete fallaría.

**`ENV PYTHONDONTWRITEBYTECODE=1` / `PYTHONUNBUFFERED=1` / `PYTHONPATH=/app`** (backend.Dockerfile) — Desactiva la escritura de archivos `.pyc` y desbufferea stdout/stderr, para que los logs de Uvicorn, Alembic y las semillas aparezcan directamente en `docker compose logs` sin quedar retenidos. **`PYTHONPATH=/app` es imprescindible**: los scripts de consola (`uvicorn`, `alembic`) no añaden el directorio de trabajo al `sys.path`, así que sin esta variable el paquete `app` quedaría como `ModuleNotFoundError: No module named 'app'`.

**`EXPOSE 2013`** (backend.Dockerfile) — Documenta que el proceso escucha en el puerto 2013 dentro de la red de contenedores. No publica nada por sí solo: el mapeo real lo hace `ports` en Compose.

**`CMD`** (backend.Dockerfile) — Proceso principal del contenedor. Encadena migraciones, semillas y servidor con `;` (no con `&&`) y con marcas `[boot]`: el log dice en qué paso va y **un fallo en Alembic o en las semillas ya no tumba la API**, porque solo el servidor debe seguir vivo. Arranca con `python -m alembic` y `python -m uvicorn`: la forma `python -m` **sí añade el directorio de trabajo al `sys.path`**, mientras que el script de consola `/usr/local/bin/uvicorn` no lo hace y el paquete `app` quedaría como `ModuleNotFoundError`. `PYTHONPATH=/app` lo refuerza. El `exec` final deja al servidor como proceso principal, que es quien recibe las señales.

**`FROM node:20-alpine`** (frontend.Dockerfile) — imagen base con Node.js 20, npm y la distribución Alpine. Aporta el entorno de ejecución JavaScript y las herramientas de compilación de Next.js.

**`ARG API_URL=http://localhost:2013/api/v1`** (frontend.Dockerfile) — Declara un argumento de construcción con valor por defecto. Compose lo envía desde `build.args`. Se usa porque las variables `NEXT_PUBLIC_*` se sustituyen al compilar, no al arrancar: hay que conocer la URL de la API antes de `next build`.

**`ENV NEXT_PUBLIC_API_URL=$API_URL`** (frontend.Dockerfile) — Exporta el build-arg como variable pública de Next.js durante el build. El valor queda incrustado en el bundle JavaScript de producción; por eso cambiar la URL exige reconstruir la imagen con otro `--build-arg`/`args`.

**`COPY package.json package-lock.json ./`** (frontend.Dockerfile) — Copia los manifiestos antes que el código. `package.json` declara dependencias (Next 14, React 18, Tailwind, shadcn, axios, etc.) y `package-lock.json` fija versiones exactas y árbol de transición. Esta capa se cachea mientras los manifiestos no cambien.

**`RUN npm ci`** (frontend.Dockerfile) — Instala node_modules DENTRO de la imagen respetando el lockfile al pie de la letra. `ci` borra cualquier instalación previa y falla si manifiesto y lock no coinciden: es la forma reproducible de empaquetar dependencias JS. La imagen resultante contiene npm y todas las librerías sin depender del `node_modules` del host.

**`COPY src ./src`**, **`COPY public ./public`**, **`COPY components.json next-env.d.ts next.config.mjs postcss.config.mjs tailwind.config.ts tsconfig.json ./`** (frontend.Dockerfile) — Copian el código fuente, los recursos estáticos y la configuración de TypeScript/Tailwind/PostCSS/Next. Se enumeran explícitamente para dejar fuera el `node_modules` local, el `.next` anterior y los archivos `.env` del repo hermano.

**`RUN npm run build`** (frontend.Dockerfile) — Ejecuta `next build` dentro de la imagen y genera el bundle optimizado en `/app/.next`. La imagen contiene la aplicación ya compilada: arrancar no requiere Node modules del host ni repetir la compilación.

**`EXPOSE 2014`** (frontend.Dockerfile) — Documenta el puerto interno del servidor `next start`. El puerto visible en el host se decide en Compose.

**`CMD ["npm", "run", "start", "--", "-p", "2014"]`** (frontend.Dockerfile) — Inicia el servidor de producción en 2014. El `--` reenvía `-p 2014` al script `next start` a través de `npm run`.

### 2.2 Claves de docker-compose.yml

**`name: cuep-programa-10`** — Nombre del proyecto Compose. Prefija la red y el volumen (`cuep-programa-10_default`, `cuep-programa-10_cuep_db_data`) para no colisionar con otros proyectos del mismo host.

**`services:`** — Declara los tres contenedores que forman la aplicación: `db` (PostgreSQL), `backend` (API FastAPI) y `frontend` (Next.js). Cada servicio se construye o se obtiene de una imagen distinta y todos comparten la red por defecto, donde se resuelven por nombre (`db`, `backend`, `frontend`).

**`image: postgres:16`** (db) — En vez de construir, el servicio usa la imagen oficial de PostgreSQL 16. Esa imagen empaqueta el servidor de base de datos, sus utilidades (`pg_isready`, `psql`) y los archivos de inicialización.

**`environment:` (db)** — Fija `POSTGRES_USER`, `POSTGRES_PASSWORD` y `POSTGRES_DB` con valores de demostración. PostgreSQL crea la base `cuep` al arrancar. La misma contraseña aparece en el `DATABASE_URL` del backend para que coincidan.

**`build:`** (backend y frontend) — Indica que la imagen se construye desde un Dockerfile y un contexto. Acepta tres sub-claves: `context`, `dockerfile` y `args`. Es la sección que conecta este programa con los repositorios CUEP.

**`context:`** — Ruta al directorio que Docker envía al daemon como contexto de build: `/media/darkseid/DATA/Repos/cuep/backend` y `/media/darkseid/DATA/Repos/cuep/frontend`. Desde ahí se copian `requirements.txt`/`package.json`, el código y el resto de archivos permitidos por los `COPY` de los Dockerfiles.

**`dockerfile:`** — Ruta al Dockerfile. Se da como **ruta absoluta** a `operative-systems-ii/programs/program-10/backend.Dockerfile` y `frontend.Dockerfile` porque los Dockerfiles viven en este repo y no dentro de los contextos CUEP. `docker compose config` resuelve y valida estas rutas sin necesidad de daemon.

**`args:`** — Variables de construcción. `API_URL: http://localhost:${BACK_PORT:-2013}/api/v1` se envía al `ARG API_URL` del frontend; Compose interpola antes el valor de `BACK_PORT`, de modo que cambiar el puerto publicado también cambia la URL incrustada en el bundle.

**`env_file:`** (backend) — Carga las variables del archivo `/media/darkseid/DATA/Repos/cuep/backend/.env.example` (valores de ejemplo: JWT, SMTP, R2, URLs, worker). Es un archivo de plantilla sin secretos reales. Aporta la configuración por defecto sin escribir secretos en el Dockerfile ni en el historial de la imagen.

**`environment:`** (backend) — Variables explícitas del contenedor. Tienen prioridad sobre `env_file`, por lo que `DATABASE_URL` apunta a `db:5432` y no al `localhost:5432` de la plantilla. Además ajusta `PUBLIC_APP_URL` y `CORS_ORIGINS` al puerto front configurado, `CUEP_API_URL` al puerto back, activa `EMAIL_DEV_MODE` y sustituye `JWT_SECRET`/`WORKER_API_KEY` por valores de demostración.

**`ports:`** — Mapeos host↔contenedor: `${DB_PORT:-5434}:5432`, `${BACK_PORT:-2013}:2013` y `${FRONT_PORT:-2014}:2014`. La sintaxis `${VAR:-valor}` usa el valor de la variable de entorno si existe y el default si no. Permite evitar conflictos con puertos ya ocupados sin editar el archivo.

**`depends_on:`** — Orden de arranque. En `backend` usa la forma larga `db: condition: service_healthy`, así que la API no inicia hasta que PostgreSQL pasa el healthcheck y se puede migrar semilla sin errores de conexión. En `frontend` usa la forma corta (`- backend`), que espera a que el contenedor backend esté iniciado antes de levantar la web.

**`healthcheck:`** (db) — Define la prueba de salud. `test: ["CMD-SHELL", "pg_isready -U cuep -d cuep"]` ejecuta la utilidad incluida en la imagen oficial de Postgres; `interval: 5s` marca la frecuencia, `timeout: 5s` el tiempo máximo de cada prueba, `retries: 12` los intentos antes de marcar el contenedor como unhealthy y `start_period: 10s` el margen inicial de arranque. Es la condición que consume `depends_on` del backend.

**`volumes:` (db)** — Monta el volumen named `cuep_db_data` en `/var/lib/postgresql/data`. Los datos sobreviven a `docker compose down` (se borran solo con `down --volumes`). El volumen se declara al final del archivo, en la sección global `volumes:`, y Compose le asigna el nombre `cuep-programa-10_cuep_db_data`.

**`restart: unless-stopped`** — Reinicia automáticamente los contenedores tras un fallo o un reinicio del host, salvo que se hayan detenido explícitamente.

### 2.3 Mapa rápido: qué se empaqueta en cada imagen

| Imagen | Herramienta que instala | Contenido resultante |
|---|---|---|
| `db` | (imagen oficial) | PostgreSQL 16 + utilidades + datos en volumen |
| `backend` | `pip install --no-cache-dir -r requirements.txt` | Python 3.12, todas las librerías Python fijadas, migraciones, semillas y código de la API |
| `frontend` | `npm ci` + `npm run build` | Node 20, node_modules exacto del lockfile y bundle `.next` de Next.js 14 |

La consecuencia es la tesis de la práctica: si se apartan el `.venv` y el `node_modules` del host, los contenedores siguen funcionando porque sus dependencias ya están dentro de las imágenes.

### 2.4 Script `scripts/importar-dev.sh`

**`SSH_TARGET`, `REMOTE_REPO`, `REMOTE_DB`** — Parámetros del servidor de desarrollo: `root@castelancarpinteyro.com`, `/opt/cuep` y la base `cuep`. Se pueden sobrescribir por variable de entorno sin editar el script.

**`do_dump()`** — Ejecuta por SSH `sudo -u postgres pg_dump -Fp --clean --if-exists -d cuep`. El formato SQL plano es portable: el servidor remoto usa PostgreSQL 17 y el contenedor local PostgreSQL 16, por lo que un volcado binario (`-Fc`) no se podría restaurar. El resultado se guarda en `backups/cuep-dev.sql`, ignorado por Git.

**`do_env()`** — Descarga `/opt/cuep/backend/.env` a `.env.dev-import` con permisos `600`. Sustituye solo el host de `DATABASE_URL` (de `localhost:5432` a `db:5432`) y ajusta `CUEP_API_URL` y `PUBLIC_APP_URL` a los puertos locales. `SMTP_*`, `TEXTBEE_*`, `R2_*`, `JWT_SECRET` y `TOTP_ENCRYPTION_KEY` se conservan tal cual: por eso la práctica puede enviar correos y SMS reales.

**`do_override()`** — Genera `docker-compose.dev-data.override.yml` con `env_file` para el backend y el build-arg `API_URL` para el frontend. No modifica el `docker-compose.yml` versionado, así que el modo demo sigue intacto.

**`exportar_url()`** — Lee la `DATABASE_URL` del archivo importado y la exporta como `CUEP_IMPORT_DATABASE_URL` para que Compose interpolate el valor en el override; la contraseña nunca aparece en el archivo YAML ni en la salida.

**`do_restore()`** — Levanta solo `db`, espera `pg_isready` y aplica el SQL con `psql -U cuep -d cuep < backups/cuep-dev.sql`. `--clean` reemplaza los objetos existentes, por lo que la base local queda convertida en una réplica de la de desarrollo. Verifica contando las tablas del esquema `public`.

**`do_up()`** — Levanta el stack completo con `-f docker-compose.yml -f docker-compose.dev-data.override.yml`. Imprime una advertencia: SMTP y TextBee reales están activos.

**`set -euo pipefail`** — Cualquier fallo SSH, de descarga o de restauración detiene el script antes de continuar con el siguiente paso.
"""


def main() -> None:
    partes = [
        "# Programa 10 — Material de estudio autónomo: Dockerfiles y Compose",
        "",
        "Documento autocontenido: incluye el código íntegro de los cuatro archivos del",
        "programa y la explicación de cada directiva y cada clave. No se necesita",
        "ningún otro documento para estudiarlo.",
        "",
        "Convención de los bloques: copia exacta de cada archivo, numerada con anchura",
        "4 y `|`. Al quitar el prefijo `NNNN|` se obtiene el fichero original.",
        "",
        "## 1. Código completo",
        "",
    ]
    for nombre, lenguaje in ARCHIVOS:
        ruta = PROGRAMA / nombre
        contenido = ruta.read_text(encoding="utf-8")
        n = len(contenido.splitlines())
        partes += [f"### {nombre} ({n} líneas)", "", bloque(ruta, lenguaje), ""]
    partes.append(EXPLICACIONES.strip())
    partes.append("")
    destino = AQUÍ / "CODE.md"
    destino.write_text("\n".join(partes), encoding="utf-8")
    print(f"Escrito {destino} ({len(destino.read_text(encoding='utf-8').splitlines())} líneas)")


if __name__ == "__main__":
    main()
