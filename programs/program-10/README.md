# Programa 10 — Docker CUEP: empaquetar dependencias

## Idea central

**Docker empaqueta TODAS las dependencias y requisitos que una aplicación
necesita para funcionar.** Esta práctica lo demuestra con el proyecto CUEP:
sin `.venv` ni `node_modules` en el host, la API y la web levantan solo con las
imágenes construidas a partir de los Dockerfiles de este directorio.

- La imagen **backend** contiene: Python 3.12, pip, **todas** las librerías
  fijadas en `requirements.txt` (FastAPI, Uvicorn, SQLAlchemy 2 async, Alembic,
  asyncpg, Pydantic v2, ReportLab, qrcode, boto3, …), además de las
  migraciones, el código `app/`, las semillas y sus plantillas JSON.
- La imagen **frontend** contiene: Node 20, npm, el `node_modules` instalado
  con `npm ci` desde `package-lock.json` y el bundle de producción generado
  por `npm run build` (`.next`).
- La imagen **db** contiene PostgreSQL 16 y sus datos en un volumen named.

En ninguna imagen se copian las dependencias del host: el `.venv` de
`cuep/backend` y el `node_modules` de `cuep/frontend` quedan fuera porque los
Dockerfiles copian rutas explícitas, no `COPY . .`.

## Archivos de este directorio

```text
programs/program-10/
├── backend.Dockerfile    imagen de la API (pip + migraciones + semillas)
├── frontend.Dockerfile   imagen de la web (npm ci + next build)
├── docker-compose.yml    orquesta db + backend + frontend
├── scripts/
│   ├── importar-dev.sh   trae la base y el .env reales del servidor (fuera de Docker)
│   ├── stack.sh          control del stack: up / stop / start / status / reset
│   └── backend-host.sh   vía de escape: solo la API, en el host
└── README.md             esta guía
```

La guía operativa con **comandos puros de Docker Compose** (sin scripts), pensada
para la presentación, está en
`reports/programa-10/GUIA_DESPLIEGUE.md` y también como sección 18 dentro de
`reports/programa-10/REPORT.md`.

Los Dockerfiles viven en **este** repositorio, pero los contextos de build son
los repositorios hermanos `/media/darkseid/DATA/Repos/cuep/backend` y
`/media/darkseid/DATA/Repos/cuep/frontend`. Por eso `dockerfile:` se pasa como
**ruta absoluta** hacia este repo; `docker compose config` lo acepta y lo
resuelve correctamente.

## ¿Qué empaqueta cada capa?

| Capa del Dockerfile | Qué contiene | Por qué está ahí |
|---|---|---|
| `FROM python:3.12-slim` | Intérprete, pip y biblioteca estándar | Es el "sistema base" de la API |
| `COPY requirements.txt` + `RUN pip install --no-cache-dir -r …` | Todas las dependencias Python con versión fija | Se hace antes de copiar el código para reutilizar la caché; `--no-cache-dir` no guarda los `.whl` |
| `COPY alembic.ini alembic app seeds scripts ./` | Migraciones, código, semillas y scripts | Son el código que las librerías empaquetadas van a ejecutar; excluye `.env` y `.venv` |
| `ENV PYTHONDONTWRITEBYTECODE` / `PYTHONUNBUFFERED` | Comportamiento de Python en contenedor | Logs directos a stdout, sin `.pyc` |
| `ENV PYTHONPATH=/app` | El paquete `app` es importable | Los scripts de consola no añaden el cwd al `sys.path` |
| `CMD ["sh","-c","alembic upgrade head; …; exec uvicorn …"]` | Arranque: migrar → sembrar → servir, con marcas `[boot]` en el log | La imagen ya trae todo lo necesario para ese comando |
| `FROM node:20-alpine` | Node y npm | Base de Next.js 14 |
| `ARG API_URL` + `ENV NEXT_PUBLIC_API_URL` | URL de la API **incrustada en el bundle** | `NEXT_PUBLIC_*` se resuelve en compile time, no en runtime |
| `COPY package.json package-lock.json` + `RUN npm ci` | Árbol exacto de dependencias JS | `npm ci` respeta el lockfile; capa cacheable |
| `COPY src public …configs` + `RUN npm run build` | Código fuente y `.next` compilado | La imagen sale con la app ya compilada |
| `EXPOSE` / `CMD` | Puertos internos y proceso principal | Documentación y arranque del contenedor |

## ¿Por qué `pip` / `npm ci` dentro del build y no desde el host?

1. **Reproducibilidad:** `requirements.txt` fija versiones con `==` y
   `package-lock.json` fija el árbol completo de dependencias JS. El mismo
   build produce el mismo conjunto de librerías.
2. **Aislamiento:** el contenedor no depende de lo que tenga instalado el
   desarrollador. No se monta ni se copia `.venv` ni `node_modules`.
3. **Caché de capas:** los manifiestos se copian primero; si solo cambia el
   código, Docker reutiliza la capa de instalación.
4. **Limpieza:** `--no-cache-dir` evita acumular paquetes descargados;
   `npm ci` parte de cero en cada build en vez de reutilizar un árbol local.

> Nota de seguridad: el contexto del repo backend contiene un `.env` real y un
> `.venv`; el del frontend contiene `node_modules`, `.next` y `.env.e2e`. Los
> Dockerfiles usan `COPY` explícito para que nada de eso entre en la imagen.
> En un despliegue real además se añadiría un `.dockerignore` en cada repo
> CUEP; aquí no se tocan esos repositorios (solo se permite escribir en
> `programs/program-10/**` y `reports/programa-10/**`).

## Puertos (configurables, con defaults sin conflicto)

| Variable | Default | Mapeo | Uso |
|---|---|---|---|
| `DB_PORT` | `5434` | `5434:5432` | PostgreSQL en el host |
| `BACK_PORT` | `2013` | `2013:2013` | API FastAPI /docs |
| `FRONT_PORT` | `2014` | `2014:2014` | Web Next.js |

Los valores dentro de la red de Compose son fijos (`db:5432`, contenedor
backend `2013`, contenedor frontend `2014`); las variables solo cambian el
puerto publicado en el host y las URLs de ejemplo incrustadas en la compilación
del front.

```bash
# Puerto alternativo, sin editar ningún archivo:
FRONT_PORT=3011 BACK_PORT=8011 DB_PORT=5434 docker compose up --build
```

Nota honesta: en este equipo los puertos 3000 y 5432 están ocupados (por eso
los defaults son 2014/2013/5434). Al redactar esta guía, **2014 también estaba
escuchando**; si ocurre lo mismo al ejecutar, usa `FRONT_PORT=3011` como en el
ejemplo anterior.

## Comandos

Desde este directorio (`programs/program-10`):

```bash
# 0) Validar el archivo sin necesidad de daemon:
docker compose config --quiet
docker compose config --services        # db / backend / frontend

# 1) Construir y levantar todo:
docker compose up --build

# 2) Verificar la API (docs de FastAPI) y la web:
curl http://localhost:2013/docs
# abrir en el navegador: http://localhost:2014

# 3) Comprobaciones útiles:
docker compose ps
docker compose logs -f backend
docker compose exec db pg_isready -U cuep -d cuep

# 4) Bajar (--volumes borra la base de datos):
docker compose down
docker compose down --volumes
```

Salida esperada de `curl http://localhost:2013/docs`: HTML de Swagger UI con
`200 OK` (el backend corre `alembic upgrade head`, luego `python seeds/load.py`
y finalmente Uvicorn en `0.0.0.0:2013`). En `http://localhost:2014` debe cargar
la portada del CUEP; las llamadas al API apuntan a
`http://localhost:2013/api/v1` porque ese valor se inyectó como build-arg
`API_URL` al compilar Next.js.

## Prueba: sin `.venv` ni `node_modules` locales

Procedimiento reversible (no destructivo) para demostrar el empaquetado:

```bash
# 1) Apartar las dependencias del host
mv /media/darkseid/DATA/Repos/cuep/backend/.venv /tmp/venv-cuep-prueba10
mv /media/darkseid/DATA/Repos/cuep/frontend/node_modules /tmp/node_modules-cuep-prueba10

# 2) Levantar solo con las imágenes
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10
docker compose up --build
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/docs
# abrir http://localhost:2014

# 3) Restaurar el entorno local
mv /tmp/venv-cuep-prueba10 /media/darkseid/DATA/Repos/cuep/backend/.venv
mv /tmp/node_modules-cuep-prueba10 /media/darkseid/DATA/Repos/cuep/frontend/node_modules
```

Resultado esperado: `200` en `/docs` y la web funcional, aunque el host ya no
tenga `.venv` ni `node_modules`. La razón es que pip instaló las librerías y
npm instaló los paquetes **dentro de las imágenes**, y la imagen frontend ya
contiene el `.next` compilado.

Esta prueba **no se ejecutó aquí**: el daemon de Docker responde
`permission denied` en este entorno (ver observación abajo). Los comandos
quedan listos para ejecutar en un host con daemon accesible.

## Verificación realizada: `docker compose config`

Comando ejecutado desde `programs/program-10` (no necesita daemon):

```bash
$ docker compose config --quiet
$ echo $?
0
$ docker compose config --services
db
backend
frontend
```

`docker compose config` completo también terminó con código 0 y mostró, entre
otras cosas, los valores resueltos:

```yaml
name: cuep-programa-10
# backend
build:
  context: /media/darkseid/DATA/Repos/cuep/backend
  dockerfile: /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/backend.Dockerfile
depends_on:
  db: {condition: service_healthy, required: true}
ports:
  - {target: 2013, published: "2013", protocol: tcp}
environment:
  DATABASE_URL: postgresql+asyncpg://cuep:cuep_demo_password@db:5432/cuep
  PUBLIC_APP_URL: http://localhost:2014
# frontend
build:
  context: /media/darkseid/DATA/Repos/cuep/frontend
  dockerfile: /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/frontend.Dockerfile
  args: {API_URL: http://localhost:2013/api/v1}
ports:
  - {target: 2014, published: "2014", protocol: tcp}
# db
image: postgres:16
healthcheck:
  test: [CMD-SHELL, "pg_isready -U cuep -d cuep"]
ports:
  - {target: 5432, published: "5434", protocol: tcp}
volumes:
  - {type: volume, source: cuep_db_data, target: /var/lib/postgresql/data}
```

Se confirma así que: las rutas absolutas de los Dockerfiles se aceptan, los
defaults de puertos se interpolan, `environment` prevalece sobre el
`DATABASE_URL` de `.env.example` y el healthcheck queda asociado al
`depends_on` del backend.

## Notas de ejecución en equipos conDocker restringido

- El comando correcto es `docker compose` (no `docker composer`).
- Si `docker compose up --build` responde `permission denied`, el daemon
  requiere privilegios: usa `sudo docker compose up --build`.
- Si `frontend` falla con `Bind for 0.0.0.0:2014 failed: port is already
  allocated`, el puerto está ocupado. Verifícalo con
  `sudo ss -ltnp | grep 2014` y, o libera ese proceso, o usa otro puerto:
  `sudo env FRONT_PORT=3011 BACK_PORT=2013 DB_PORT=5434 docker compose up --build -d`.
  Después abre `http://localhost:3011` y `http://localhost:2013/docs`.
  Los puertos por defecto son **2013 (API), 2014 (web) y 5434 (PostgreSQL)**, ya
  que 3000/3001 y 5433 estaban ocupados en el equipo.

## Importar la base y el entorno reales del servidor de desarrollo

`scripts/importar-dev.sh` trae a Docker la base `cuep` y las variables de
entorno del despliegue real (`root@castelancarpinteyro.com`, `/opt/cuep`):

```bash
cd programs/program-10
./scripts/importar-dev.sh          # equivale a: dump → env → restore → up
./scripts/importar-dev.sh dump     # solo pg_dump por SSH
./scripts/importar-dev.sh env      # solo .env + override
./scripts/importar-dev.sh restore  # solo restauración en el contenedor db
./scripts/importar-dev.sh status
```

- El volcado se hace en **SQL plano** (`pg_dump -Fp --clean --if-exists`) porque
  el servidor tiene PostgreSQL 17 y la imagen `postgres:16` no puede leer un
  dump binario de la versión superior.
- `backups/cuep-dev.sql`, `.env.dev-import` y
  `docker-compose.dev-data.override.yml` están ignorados por Git. **Ningún
  secreto ni dato real se versiona**: se descargan al ejecutar el script.
- El `DATABASE_URL` importado se reescribe por completo: host `db:5432` y
  contraseña local (`DB_PASSWORD`, por defecto `cuep_demo_password`). La
  contraseña del servidor no sirve en el contenedor, porque el rol `cuep` local
  tiene la del volumen; el script además ejecuta `ALTER ROLE cuep WITH PASSWORD
  ...` tras restaurar para que ambos coincidan siempre.
- **ADVERTENCIA:** el script no pide confirmación. Al levantar el stack se
  copian `SMTP_*` y `TEXTBEE_*` reales, así que los correos y SMS que genere la
  aplicación serán reales y llegarán a personas reales. La restauración usa
  `--clean` y reemplaza la base local del contenedor.
- Para volver al modo demo, basta con no usar el override:
  `docker compose down && docker compose up --build`.

## Encender y apagar el stack en la clase

`scripts/stack.sh` centraliza el ciclo de vida completo para que en la
presentación sea una sola orden:

```bash
cd programs/program-10

./scripts/stack.sh check     # preflight: daemon, puertos y si hay datos reales
./scripts/stack.sh up        # construye, levanta y ESPERA a que esté sano
./scripts/stack.sh status    # tabla de estado + comprobación de la API
./scripts/stack.sh stop      # apaga (conserva contenedores y datos)
./scripts/stack.sh start     # enciende sin reconstruir (rápido)
./scripts/stack.sh restart   # stop + start
./scripts/stack.sh down      # elimina contenedores y red (la base se conserva)
./scripts/stack.sh logs backend
./scripts/stack.sh reset     # borra la base, reconstruye y deja el stack limpio
```

Blindaje aplicado en `docker-compose.yml`:

| Medida | Para qué sirve |
|---|---|
| `healthcheck` del backend (`/openapi.json`) | Compose sabe si la API responde de verdad, no solo si el proceso existe |
| `healthcheck` del frontend (Node `fetch`) | Idéntico para la web |
| `frontend.depends_on: backend: condition: service_healthy` | La web **solo** arranca cuando la API ya está sana: arranque determinista |
| `init: true` | `tini` como PID 1: Uvicorn y Next reciben `SIGTERM` y cierran limpio |
| `stop_grace_period: 20s` (30s en `db`) | Tiempo de gracia para que las conexiones cierren sin cortes |
| `restart: unless-stopped` | Si un contenedor se cae, vuelve solo |
| `stack.sh up` espera `healthy` | Si algo falla, el script te imprime los logs en vez de dejarte esperando |

Además `stack.sh up` comprueba la API con `curl` al terminar y, si el backend no
llega a `healthy`, muestra `docker compose logs --tail 30 backend` para que el
diagnóstico salga en la misma consola.

## Levantar solo el backend en el host (si el contenedor no arranca)

Si el contenedor `backend` no levanta pero el front ya está sirviendo en
`2014`, la API se puede ejecutar en el host contra la **misma base importada**:

```bash
cd programs/program-10
./scripts/backend-host.sh          # Ctrl+C para detenerlo
```

El script carga `.env.dev-import`, apunta la `DATABASE_URL` al contenedor `db`
publicado en `127.0.0.1:5434` y levanta Uvicorn en `0.0.0.0:2013`. Como la
página de sedes es un componente cliente (React Query), el navegador pide
`http://localhost:2013/api/v1/sedes` y recibe los datos reales. Si después
quieres levantar el backend en Docker, detén antes este proceso para no tener
conflicto de puerto.

## Limitación honesta del entorno

- Docker CLI 29.1.3 / Compose v5.8.0 están instalados, pero el daemon no es
  accesible: `docker info` → `permission denied while trying to connect to the
  docker API at unix:///var/run/docker.sock`. Por eso **no se ejecutó**
  `docker compose up` ni se construyeron imágenes aquí; solo se validó la
  configuración.
- Los contextos apuntan a repositorios hermanos (`cuep/backend`,
  `cuep/frontend`) que no este repo; los Dockerfiles se referencian por ruta
  absoluta porque viven en `operative-systems-ii/programs/program-10`.
- Los valores de `env_file` y `environment` son de demostración (provenientes
  de `.env.example`): no hay secretos reales en estos archivos ni en las
  imágenes.
