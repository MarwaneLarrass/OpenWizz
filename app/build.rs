//! Donne au fichier .exe son icône, sa fiche de description et ses réglages de sécurité.

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-changed=assets/openwizz.ico");
    // Les DLL de Windows viennent de System32, jamais d'un fichier du même nom posé à côté de l'application.
    println!("cargo:rustc-link-arg=/DEPENDENTLOADFLAG:0x800");
    let mut resource = winresource::WindowsResource::new();
    resource.set_icon("assets/openwizz.ico").set("ProductName", "OpenWizz").set("FileDescription", "OpenWizz").set_language(0x040C);
    // L'application fonctionne aussi sans icône, sur un ordinateur sans les outils de Windows.
    if let Err(e) = resource.compile() {
        println!("cargo:warning=Icône non ajoutée : {e}");
    }
}
