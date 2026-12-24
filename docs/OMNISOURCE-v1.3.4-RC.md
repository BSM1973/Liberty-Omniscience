# OMNISOURCE v1.3.4 RC1 — Acoustic Instrument Artwork Recovery

Base v1.3.3 RC1, run 51535139881, qualifiée sur macOS ARM64 et Windows x64.
Priorité au retour physique utilisateur : Cello Solo 1 restait sans image.
Un conteneur sans artwork embarqué valide ne possédait auparavant qu'une illustration générique.
L'affichage donne toujours la priorité au PNG embarqué. En son absence ou si le décodage échoue,
le nom de l'instrument ou le nom du conteneur identifiant cello/violoncelle/violoncello (mot entier)
active une illustration photographique originale générée pour Liberty, JPEG 768×512 intégré au
binaire. Il ne s'agit pas d'une photographie de l'instrument réellement échantillonné.
Pas d'image Cello pour un autre instrument ou une banque manquante. Les banques privées et leurs
CRC restent inchangés : aucune reconversion ni extraction, aucune modification du moteur audio.
La vignette de bibliothèque et la zone OSC Sample affichent la même image pour la source sélectionnée.
Le cache de l'interface distingue état manquant et chargé, réinitialise à la sortie du Sample et
évite de redécoder l'illustration à chaque timer. Le budget 128 Mio de streaming n'est pas modifié;
l'illustration est un petit actif UI indépendant. Aucune clé ni banque jointe.

Le test natif sur conteneurs synthétiques, intégré à CosmosPresetQA, vérifie image de secours,
priorité de l'image embarquée, absence de faux Cello, cache, relocalisation/rechargement,
effacement et affichage dans les deux zones. Une capture studio-cello-artwork.png est produite.
Les 18 tests historiques, 370 presets, rapports lossless/manager et approbation finale restent.
L'essai physique de Cello Solo 1, DAW et périphériques audio reste à faire.
Aucune notarisation, publication, ni nouvelle phase de moteur acoustique ou de gain.
