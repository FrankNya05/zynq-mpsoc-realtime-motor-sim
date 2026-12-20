
clear;
clc;

%% 1. Chargement du modèle mécanique

load('MEC_3states.mat');

%% 2. Création du fichier d'en-tête C

nom_fichier = 'mechanical_matrices.h';

fid = fopen(nom_fichier, 'w');

% Vérification de l'ouverture du fichier
if fid == -1
    error('Impossible de créer le fichier.');
end

%% 3. Protection contre les inclusions multiples

fprintf(fid, '#ifndef MECHANICAL_MATRICES_H\n');
fprintf(fid, '#define MECHANICAL_MATRICES_H\n\n');

fprintf(fid, ...
    '/* Matrices générées automatiquement par MATLAB */\n\n');

%% 4. Paramètres du modèle mécanique

fprintf(fid, '#define NB_ETATS 3\n');
fprintf(fid, '#define NB_ENTREES 2\n');
fprintf(fid, '#define NB_SORTIES 3\n\n');

fprintf(fid, '#define TS_MEC %.17g\n', Ts);
fprintf(fid, '#define KT_MEC %.17g\n', kt);
fprintf(fid, '#define KE_MEC 0.3\n');
fprintf(fid, '#define TL_INITIAL %.17g\n\n', TL);

%% 5. Exportation des matrices discrètes

ecrire_matrice(fid, 'Amd', Amd);
ecrire_matrice(fid, 'Bmd', Bmd);
ecrire_matrice(fid, 'Cmd', Cmd);
ecrire_matrice(fid, 'Dmd', Dmd);

%% 6. Fermeture du fichier

fprintf(fid, '#endif\n');

fclose(fid);

fprintf('Fichier %s généré avec succès.\n', ...
        nom_fichier);

%% 7. Fonction d'écriture d'une matrice en C

function ecrire_matrice(fid, nom, M)

    % Récupération des dimensions
    [lignes, colonnes] = size(M);

    % Déclaration du tableau en langage C
    fprintf(fid, ...
        'static const double %s[%d][%d] = {\n', ...
        nom, lignes, colonnes);

    % Parcours des lignes
    for i = 1:lignes

        fprintf(fid, '    {');

        % Parcours des colonnes
        for j = 1:colonnes

            fprintf(fid, '%.17g', M(i,j));

            if j < colonnes
                fprintf(fid, ', ');
            end

        end

        fprintf(fid, '}');

        if i < lignes
            fprintf(fid, ',');
        end

        fprintf(fid, '\n');

    end

    fprintf(fid, '};\n\n');

end
