--------------------------------------------------------------------------------
-- buck_axi.vhd - Projet GEI1093
-- Bloc de registres AXI-Lite autour du modele buck (buck_top).
-- Permet a l'A53 et au R5 coeur 0 de lire ia, iL, NUM_PAS
-- et d'ecrire e et le rapport cyclique, a l'adresse 0x8000_0000.
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;
use work.buck_coeffs_pkg.all;

entity buck_axi is
    port (
        -- Horloge et reset communs au bus et au modele
        s_axi_aclk    : in  std_logic;                      -- pl_clk0, 100 MHz
        s_axi_aresetn : in  std_logic;                      -- peripheral_aresetn, actif bas

        -- Canal AW : adresse d'ecriture
        s_axi_awaddr  : in  std_logic_vector(4 downto 0);   -- 5 bits : 0x00 a 0x1C
        s_axi_awprot  : in  std_logic_vector(2 downto 0);   -- non utilise, exige par la norme
        s_axi_awvalid : in  std_logic;
        s_axi_awready : out std_logic;

        -- Canal W : donnee d'ecriture
        s_axi_wdata   : in  std_logic_vector(31 downto 0);
        s_axi_wstrb   : in  std_logic_vector(3 downto 0);   -- octets valides
        s_axi_wvalid  : in  std_logic;
        s_axi_wready  : out std_logic;

        -- Canal B : reponse d'ecriture
        s_axi_bresp   : out std_logic_vector(1 downto 0);   -- "00" = OK
        s_axi_bvalid  : out std_logic;
        s_axi_bready  : in  std_logic;

        -- Canal AR : adresse de lecture
        s_axi_araddr  : in  std_logic_vector(4 downto 0);
        s_axi_arprot  : in  std_logic_vector(2 downto 0);
        s_axi_arvalid : in  std_logic;
        s_axi_arready : out std_logic;

        -- Canal R : donnee de lecture
        s_axi_rdata   : out std_logic_vector(31 downto 0);
        s_axi_rresp   : out std_logic_vector(1 downto 0);
        s_axi_rvalid  : out std_logic;
        s_axi_rready  : in  std_logic;

        -- Interruptions vers le PS
        irq_10us      : out std_logic;                      -- vers pl_ps_irq0[0] (121)
        irq_mli       : out std_logic;                      -- vers pl_ps_irq0[1] (122)

        -- Sorties de mise au point, pour l'ILA
        dbg_x_il_neg  : out std_logic_vector(47 downto 0);
        dbg_x_vc      : out std_logic_vector(47 downto 0);
        dbg_x_ia      : out std_logic_vector(47 downto 0);
        dbg_sw_diode  : out std_logic;
        dbg_gw        : out std_logic;
        dbg_rapport   : out std_logic_vector(7 downto 0);
        dbg_pret      : out std_logic;
        dbg_top_200ns : out std_logic
    );
end buck_axi;

architecture rtl of buck_axi is

    -- 1) Copies internes des sorties AXI (on doit pouvoir les relire)
    signal axi_awready : std_logic := '0';
    signal axi_wready  : std_logic := '0';
    signal axi_bvalid  : std_logic := '0';
    signal axi_arready : std_logic := '0';
    signal axi_rvalid  : std_logic := '0';
    signal axi_rdata   : std_logic_vector(31 downto 0) := (others => '0');

    -- 2) Registres lus par les processeurs, figes au top_10us
    signal reg_ia      : t_etat := (others => '0');                 -- IA_BAS / IA_HAUT
    signal reg_il      : t_etat := (others => '0');                 -- IL_BAS / IL_HAUT
    signal reg_num_pas : unsigned(31 downto 0) := (others => '0');  -- NUM_PAS

    -- 3) Registres ecrits par les processeurs
    signal reg_e_bas   : std_logic_vector(31 downto 0) := (others => '0'); -- E_BAS recu
    signal e_attente   : t_etat := (others => '0');                 -- e complet, pas encore actif
    signal e_nouveau   : std_logic := '0';                          -- '1' = un e attend le top_10us
    signal e_actif     : t_etat := (others => '0');                 -- e utilise par le modele
    signal reg_rapport : unsigned(7 downto 0) := (others => '0');   -- RAPPORT (0..250)

    -- 4) Fils vers et depuis le modele buck_top
    signal s_e_eff     : t_etat;                                    -- e vu par buck_coeur
    signal s_x_il_neg  : t_etat;
    signal s_x_vc      : t_etat;
    signal s_x_ia      : t_etat;
    signal s_rapport   : unsigned(7 downto 0);
    signal s_top_10us  : std_logic;
    signal s_top_mli   : std_logic;

begin

    ----------------------------------------------------------------------------
    -- Bloc C : canal d'ecriture AXI (AW + W + B) et activation de e
    ----------------------------------------------------------------------------
    process(s_axi_aclk)
    begin
        if rising_edge(s_axi_aclk) then
            if s_axi_aresetn = '0' then
                axi_awready <= '0';
                axi_wready  <= '0';
                axi_bvalid  <= '0';
                reg_e_bas   <= (others => '0');
                e_attente   <= (others => '0');
                e_nouveau   <= '0';
                e_actif     <= (others => '0');
                reg_rapport <= (others => '0');
            else
                -- Par defaut, ready ne dure qu'un coup d'horloge
                axi_awready <= '0';
                axi_wready  <= '0';

                -- 1) Adresse et donnee presentes, aucune reponse en cours : on accepte
                if axi_awready = '0' and s_axi_awvalid = '1' and s_axi_wvalid = '1'
                   and axi_bvalid = '0' then
                    axi_awready <= '1';
                    axi_wready  <= '1';
                end if;

                -- 2) Activation de e au debut du pas de 10 us
                if s_top_10us = '1' and e_nouveau = '1' then
                    e_actif   <= e_attente;
                    e_nouveau <= '0';
                end if;

                -- 3) Echange realise : on range la donnee et on repond
                if axi_awready = '1' and s_axi_awvalid = '1'
                   and axi_wready = '1' and s_axi_wvalid = '1' then
                    case s_axi_awaddr(4 downto 2) is
                        when "010" =>                               -- 0x08 E_BAS
                            reg_e_bas <= s_axi_wdata;
                        when "011" =>                               -- 0x0C E_HAUT
                            e_attente <= signed(s_axi_wdata(15 downto 0) & reg_e_bas);
                            e_nouveau <= '1';
                        when "100" =>                               -- 0x10 RAPPORT
                            -- sature a 250 sur les 32 bits recus (300 ne donne pas 44)
                            if unsigned(s_axi_wdata) > 250 then
                                reg_rapport <= to_unsigned(250, 8);
                            else
                                reg_rapport <= unsigned(s_axi_wdata(7 downto 0));
                            end if;
                        when others =>                              -- lecture seule
                            null;
                    end case;
                    axi_bvalid <= '1';

                -- 4) Le processeur a lu la reponse : fin de l'ecriture
                elsif axi_bvalid = '1' and s_axi_bready = '1' then
                    axi_bvalid <= '0';
                end if;
            end if;
        end if;
    end process;

    ----------------------------------------------------------------------------
    -- Bloc D : canal de lecture AXI (AR + R)
    -- Les bits 4..2 de l'adresse donnent le numero du registre (0x00 a 0x1C).
    ----------------------------------------------------------------------------
    process(s_axi_aclk)
    begin
        if rising_edge(s_axi_aclk) then
            if s_axi_aresetn = '0' then
                axi_arready <= '0';
                axi_rvalid  <= '0';
                axi_rdata   <= (others => '0');
            else
                -- Par defaut, ready ne dure qu'un coup d'horloge
                axi_arready <= '0';

                -- 1) Adresse presente, aucune donnee en attente : on accepte
                if axi_arready = '0' and s_axi_arvalid = '1' and axi_rvalid = '0' then
                    axi_arready <= '1';
                end if;

                -- 2) Echange realise : on prepare la donnee et on la presente
                if axi_arready = '1' and s_axi_arvalid = '1' then
                    case s_axi_araddr(4 downto 2) is
                        when "000" =>                               -- 0x00 IA_BAS
                            axi_rdata <= std_logic_vector(reg_ia(31 downto 0));
                        when "001" =>                               -- 0x04 IA_HAUT (signe etendu)
                            axi_rdata <= std_logic_vector(resize(reg_ia(47 downto 32), 32));
                        when "010" =>                               -- 0x08 E_BAS (relecture)
                            axi_rdata <= reg_e_bas;
                        when "011" =>                               -- 0x0C E_HAUT (relecture)
                            axi_rdata <= std_logic_vector(resize(e_attente(47 downto 32), 32));
                        when "100" =>                               -- 0x10 RAPPORT (relecture)
                            axi_rdata <= x"000000" & std_logic_vector(reg_rapport);
                        when "101" =>                               -- 0x14 NUM_PAS
                            axi_rdata <= std_logic_vector(reg_num_pas);
                        when "110" =>                               -- 0x18 IL_BAS
                            axi_rdata <= std_logic_vector(reg_il(31 downto 0));
                        when others =>                              -- 0x1C IL_HAUT (signe etendu)
                            axi_rdata <= std_logic_vector(resize(reg_il(47 downto 32), 32));
                    end case;
                    axi_rvalid <= '1';

                -- 3) Le processeur a pris la donnee : fin de la lecture
                elsif axi_rvalid = '1' and s_axi_rready = '1' then
                    axi_rvalid <= '0';
                end if;
            end if;
        end if;
    end process;

    ----------------------------------------------------------------------------
    -- Bloc E : logique temps reel
    --   Au top_10us, on fige ia et -iL (etat calcule au pas precedent de
    --   200 ns, stable pendant ce coup d'horloge) et on compte le pas.
    --   NUM_PAS vaut un multiple de 5 a chaque top_mli (tous les compteurs
    --   partent de 0 au reset).
    ----------------------------------------------------------------------------
    process(s_axi_aclk)
    begin
        if rising_edge(s_axi_aclk) then
            if s_axi_aresetn = '0' then
                reg_ia      <= (others => '0');
                reg_il      <= (others => '0');
                reg_num_pas <= (others => '0');
            elsif s_top_10us = '1' then
                reg_ia      <= s_x_ia;
                reg_il      <= s_x_il_neg;
                reg_num_pas <= reg_num_pas + 1;
            end if;
        end if;
    end process;

    -- e vu par buck_coeur : buck_coeur lit e pendant le coup ou top_200ns = '1',
    -- qui est aussi celui de top_10us. On lui donne donc directement la valeur
    -- en attente pendant ce coup (meme astuce que gen_mli pour le rapport).
    s_e_eff <= e_attente when (s_top_10us = '1' and e_nouveau = '1') else e_actif;

    ----------------------------------------------------------------------------
    -- Bloc F : modele buck_top (inchange) et sorties
    ----------------------------------------------------------------------------
    u_buck : entity work.buck_top
        port map (
            clk        => s_axi_aclk,
            resetn     => s_axi_aresetn,
            rapport_in => reg_rapport,
            e          => s_e_eff,
            x_il_neg   => s_x_il_neg,
            x_vc       => s_x_vc,
            x_ia       => s_x_ia,
            sw_diode   => dbg_sw_diode,
            gw         => dbg_gw,
            rapport    => s_rapport,
            pret       => dbg_pret,
            top_200ns  => dbg_top_200ns,
            top_10us   => s_top_10us,
            top_mli    => s_top_mli
        );

    -- Sorties AXI
    s_axi_awready <= axi_awready;
    s_axi_wready  <= axi_wready;
    s_axi_bresp   <= "00";            -- toujours OKAY
    s_axi_bvalid  <= axi_bvalid;
    s_axi_arready <= axi_arready;
    s_axi_rdata   <= axi_rdata;
    s_axi_rresp   <= "00";            -- toujours OKAY
    s_axi_rvalid  <= axi_rvalid;

    -- Interruptions (impulsions d'un coup d'horloge : front montant cote GIC)
    irq_10us <= s_top_10us;
    irq_mli  <= s_top_mli;

    -- Sorties de mise au point pour l'ILA
    dbg_x_il_neg <= std_logic_vector(s_x_il_neg);
    dbg_x_vc     <= std_logic_vector(s_x_vc);
    dbg_x_ia     <= std_logic_vector(s_x_ia);
    dbg_rapport  <= std_logic_vector(s_rapport);

end rtl;
