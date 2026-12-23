# OMNISOURCE v1.3.2 RC1 — Professional Lossless Audio Streaming

Candidat de développement. La v1.3.1 RC1 (run 51357423658) est la base CI qualifiée.
Les presets, DSP, gains, MULTI, SFZ, projets, bibliothèque native et anciens conteneurs
restent compatibles ; aucun échantillon ou fichier de clé privé n'est distribué.

## Format et utilisation

Le convertisseur accepte toujours le conteneur OMNISOURCE scellé (CRC) en entrée.
Le mode historique reste le défaut (OMNIENC v1) ; sélectionner explicitement le format
compressé et chiffré OMNIENC v2 :

```sh
OmnisourceProtect --lossless KEYFILE INPUT.omnisource OUTPUT.omnisource
```

Le fichier de clé privé de 32 octets est séparé. Pour le développement, le plugin
utilise la variable d'environnement `OMNISOURCE_KEY_FILE`. Le résultat est vérifié en
lecture intégrale avant création atomique par lien dur, sans écrasement. Le fichier
source reste inchangé. Le conteneur est destiné à un dossier de bibliothèque OMNISOURCE
interne ou externe, exactement comme la v1.3.0.

OMNIENC v2 conserve le flux original octet pour octet. Chaque page logique de 64 Kio
est compressée indépendamment avec zlib/DEFLATE, ou stockée brute si la compression
n'est pas strictement plus petite. Un index de 32 octets par page sur le disque contient
quatre entiers LE de 64 bits : offset physique, taille stockée, taille décodée et codec
(0 brut / 1 zlib). Le header de 56 octets contient la version, taille logique et
matériel aléatoire par fichier. Le numéro de page, le header et le record d'index sont
AAD AES-256-GCM ; le tag de 16 octets est vérifié avant toute décompression. Les tailles, offsets, codecs, adjacences et résultat exact de l'inflate sont
contrôlés, sans table d'index compressé chargée en RAM. La lecture seekable restitue
les mêmes offsets logiques et le CRC original ; les anciennes versions restent
lisibles.

Le lecteur maintient des buffers fixes pour le ciphertext, la page décodée et le
plaintext compressé ; l'allocateur zlib est borné à une arène de 128 Kio, sans
allocation d'inflate hors de cette arène. L'ensemble des buffers et une réserve
de 64 Kio pour les frais stream/crypto sont comptabilisés par banque dans le budget
OMNISOURCE 128 Mio. Le lecteur legacy conserve son propre budget. Le chargement/scan
est hors callback ; les défauts de cache sont traités par le worker SSD existant.
Aucun déchiffrement, décompression ou lecture disque dans le callback audio, ni WAV
ou PCM extrait sur disque au playback. La mémoire des buffers comptabilisés n'est
pas une mesure indépendante du RSS global ou de l'allocateur interne OpenSSL.

## Qualification

Le nouveau test natif `OmnisourceLosslessStreaming` impose égalité intégrale des octets,
seeks y compris interblocs, compatibilité legacy protégé et clair, égalité
PCM 8/16/24/32 bits entier et float32, mono/stéréo, fallback brut, clé incorrecte,
index altéré, tag, troncature, permutation, longueur/codec hors bornes, flux DEFLATE
authentifié mais invalide, expansion hors limite, catalogue avec et sans clé,
worker et refus de budget insuffisant. Les rapports natifs sont revalidés par
l'approbation finale CI. Aucun test historique n'est supprimé.

Linux, fixture synthétique : 524816 octets d'origine, 134687 octets protégés v2
(12 pages compressées, 1 brute), cinq formats PCM exacts et worker vérifié.
La référence Cello Solo 1 privée a été reconstruite localement (540 WAV originaux,
1080 régions comparées par opcodes) et a chargé le conteneur chiffré compressé : 1 141 714 242 octets avant, 834 071 764 octets après (−26,95 %), égalité intégrale des octets vérifiée en lecture séquentielle bornée, 77 777 700 octets de mémoire comptabilisés, page worker lue. Le test reste local Linux.
Les données et les clés ne sont pas incluses dans ce dépôt.

Aucune mesure de débit SSD physique, aucun test musical physique ou zéro dropout.
La protection du conteneur ne garantit pas un DRM absolu. La distribution commerciale
des clés et les droits des samples tiers doivent être validés séparément. Pas de
notarisation ni publication.
