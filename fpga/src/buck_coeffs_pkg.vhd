-- buck_coeffs_pkg.vhd : FICHIER GENERE par modele_bit_a_bit.py, ne pas modifier a la main.
-- Coefficients du buck a 200 ns (BUCK.mat), en virgule fixe.
--   coefficients : signes, 44 bits dont 32 apres la virgule
--   etats/entrees: signes, 48 bits dont 32 apres la virgule
-- Indice de mode = 2*gw + sw : 0 = S ouvert/D bloquee, 1 = S ouvert/D passante,
--                              2 = S ferme/D bloquee,  3 = S ferme/D passante.
-- Etats : 0 = -iL, 1 = vC, 2 = ia.   Entrees : 0 = Vs, 1 = e.
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;

package buck_coeffs_pkg is

    constant NF     : natural := 32;   -- bits apres la virgule
    constant W_ETAT : natural := 48;   -- largeur des etats et entrees
    constant W_COEF : natural := 44;   -- largeur des coefficients

    subtype t_etat is signed(W_ETAT - 1 downto 0);
    subtype t_coef is signed(W_COEF - 1 downto 0);

    type t_mat_a  is array (0 to 3, 0 to 2, 0 to 2) of t_coef;  -- (mode, ligne, colonne)
    type t_mat_b  is array (0 to 3, 0 to 2, 0 to 1) of t_coef;
    type t_mat_c1 is array (0 to 3, 0 to 2) of t_coef;          -- ligne V_diode de C
    type t_mat_d1 is array (0 to 3, 0 to 1) of t_coef;          -- ligne V_diode de D

    constant VS_FIXE    : t_etat := x"006400000000";   -- 100 V
    constant SEUIL_FIXE : t_etat := x"00001999999A";   -- 0.1 V

    constant MAT_A : t_mat_a := (
        0 => ((x"FFF01059EEA", x"000000042FA", x"FFFFFFFFFFF"),
              (x"FFFFFFFFDC4", x"000FFFFFFBB", x"FFFFFFBA185"),
              (x"00000000000", x"000001F3522", x"000FFFFB731")),
        1 => ((x"000FFFFDD54", x"00000831266", x"FFFFFFFFEE2"),
              (x"FFFFFFBA185", x"000FFFFFE9D", x"FFFFFFBA185"),
              (x"FFFFFFFFFBC", x"000001F3522", x"000FFFFB731")),
        2 => ((x"000FFFFDD54", x"00000831266", x"FFFFFFFFEE2"),
              (x"FFFFFFBA185", x"000FFFFFE9D", x"FFFFFFBA185"),
              (x"FFFFFFFFFBC", x"000001F3522", x"000FFFFB731")),
        3 => ((x"000FFFFEE1B", x"0000083126A", x"FFFFFFFFEE2"),
              (x"FFFFFFBA185", x"000FFFFFE9D", x"FFFFFFBA185"),
              (x"FFFFFFFFFBC", x"000001F3522", x"000FFFFB731"))
    );

    constant MAT_B : t_mat_b := (
        0 => ((x"FFFFFFFDE83", x"00000000000"),
              (x"00000000000", x"00000000044"),
              (x"00000000000", x"FFFFFE0CADE")),
        1 => ((x"00000000000", x"00000000000"),
              (x"00000000000", x"00000000044"),
              (x"00000000000", x"FFFFFE0CADE")),
        2 => ((x"FFFFF7CED9A", x"00000000000"),
              (x"0000000011E", x"00000000044"),
              (x"00000000000", x"FFFFFE0CADE")),
        3 => ((x"FFFFFBE76CB", x"00000000000"),
              (x"0000000008F", x"00000000044"),
              (x"00000000000", x"FFFFFE0CADE"))
    );

    constant MAT_C1 : t_mat_c1 := (
        0 => (x"3E601059DCD", x"000FF7D3069", x"FFFFFFDD1E0"),
        1 => (x"00000418933", x"000000010C7", x"00000000000"),
        2 => (x"00000418933", x"000000010C7", x"00000000000"),
        3 => (x"0000020C49B", x"00000000863", x"00000000000")
    );

    constant MAT_D1 : t_mat_d1 := (
        0 => (x"000004167BB", x"00000000022"),
        1 => (x"00000000004", x"00000000000"),
        2 => (x"000FFFFEF35", x"00000000000"),
        3 => (x"0007FFFFBCE", x"00000000000")
    );

end package buck_coeffs_pkg;
